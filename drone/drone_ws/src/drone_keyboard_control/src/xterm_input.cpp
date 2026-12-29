// tmux 클라이언트의 WINDOWID로 xterm을 찾아 그 창의 실제 X11 키 이벤트만 읽는다.
#include "xterm_input.hpp"
#include <X11/Xlib.h>
#include <X11/XKBlib.h>
#include <X11/keysym.h>
#include <chrono>
#include <cstdio>
#include <fcntl.h>
#include <fstream>
#include <sstream>
#include <unistd.h>

namespace flight {
using Clock = std::chrono::steady_clock;

// pane을 직접 조작할 수 있는 클라이언트만 찾아 복사 모드와 명령 모드를 제외한다.
static std::set<int> clients(const std::string &pane) {
  // 고정 명령만 실행하고 서버 응답이 늦으면 100 ms 뒤 입력을 차단한다.
  FILE *pipe = popen(
      "timeout 0.1 tmux list-clients -F "
      "'#{client_pid} #{pane_id} #{client_readonly} #{pane_in_mode} #{client_key_table}' 2>/dev/null",
      "r");
  if (!pipe) return {};
  std::set<int> ids;  // 환경에서 창 번호를 찾을 클라이언트 PID를 모은다.
  char line[512];     // 클라이언트 한 줄을 읽어 필드별로 분리한다.
  while (fgets(line, sizeof line, pipe)) {
    std::istringstream row(line);  // 공백을 기준으로 tmux 필드를 읽는다.
    int pid;                       // 서버가 보고한 클라이언트 프로세스 번호다.
    std::string current, readonly, mode, table;  // 활성 pane, 읽기 전용, 복사 모드, 키 테이블 순이다.
    if (row >> pid >> current >> readonly >> mode >> table && current == pane && readonly == "0" &&
        mode == "0" && table == "root")
      ids.insert(pid);
  }
  if (pclose(pipe) != 0) return {};
  return ids;
}

// display에서 window와 모든 자식의 ID를 windows에 모아 VT 위젯에도 입력을 연결한다.
static void collect(Display *display, Window window, std::set<Window> &windows) {
  Window root, parent;         // XQueryTree가 함께 반환하는 루트와 부모 창이다.
  Window *children = nullptr;  // Xlib가 할당한 직계 자식 목록이다.
  unsigned count = 0;          // 재귀 순회의 범위를 자식 수로 제한한다.
  if (!XQueryTree(display, window, &root, &parent, &children, &count)) return;
  windows.insert(window);
  for (unsigned i = 0; i < count; ++i) {  // i로 각 자식 창을 한 번 방문한다.
    collect(display, children[i], windows);
  }
  XFree(children);
}

struct XtermInput::Connection {
  // 연결이 끝나면 XCloseDisplay로 구독도 함께 정리한다.
  std::unique_ptr<Display, decltype(&XCloseDisplay)> display{XOpenDisplay(nullptr), XCloseDisplay};
  std::string pane;                // 실행 시 받은 tmux pane ID로 활성 여부를 검사한다.
  int pid = 0;                     // 첫 연결에서 선택한 클라이언트만 계속 추적한다.
  std::set<Window> windows;        // 포커스를 허용할 xterm과 자식 창들이다.
  KeyState state;                  // 입력 표본 사이에 물리 키 상태를 보존한다.
  Clock::time_point next_check{};  // tmux 프로세스 호출을 50 ms 간격으로 제한한다.
  bool visible = false;            // 마지막 tmux 조회에서 조종 pane이 활성인지 기록한다.

  // X 서버에 왕복 요청을 보내 포커스와 그 이전에 발생한 이벤트를 함께 받는다.
  Window focus() {
    Window focused;  // 현재 키 입력 대상 창이다.
    int revert;      // 포커스 소실 시 X 서버의 복귀 정책을 받는다.
    XGetInputFocus(display.get(), &focused, &revert);
    return focused;
  }
};

// pane 후보 중 포커스가 있는 창을 선택하고 기본 키 기호를 물리 코드에 연결한다.
XtermInput::XtermInput(const std::string &pane) : connection_(std::make_unique<Connection>()) {
  auto &conn = *connection_;           // 생성 중인 연결의 창 목록과 키맵을 직접 갱신한다.
  auto *display = conn.display.get();  // 소유권은 연결 객체에 두고 Xlib에 주소만 넘긴다.
  if (!display) throw std::runtime_error("X11 화면을 열 수 없습니다.");
  conn.pane = pane;
  const auto focused = conn.focus();           // 여러 클라이언트 중 현재 창을 식별한다.
  std::map<int, std::set<Window>> candidates;  // PID별로 유효한 창 트리를 저장한다.
  // pid에 해당하는 tmux 클라이언트의 시작 환경에서 xterm 창 번호를 찾는다.
  for (int pid : clients(pane)) {
    std::ifstream env("/proc/" + std::to_string(pid) + "/environ");  // NUL로 구분된 환경이다.
    std::string entry;  // 한 번에 환경 항목 하나만 검사한다.
    while (std::getline(env, entry, '\0')) {
      if (entry.rfind("WINDOWID=", 0) != 0) continue;
      std::set<Window> tree;  // 실제로 조회된 창만 후보로 남긴다.
      collect(display, std::strtoul(entry.c_str() + 9, nullptr, 10), tree);
      if (!tree.empty()) candidates.emplace(pid, tree);
      break;
    }
  }
  // pid와 tree를 함께 검사해 모호한 창에서의 입력을 거절한다.
  for (const auto &[pid, tree] : candidates) {
    if (tree.count(focused) || candidates.size() == 1) {
      if (conn.pid) throw std::runtime_error("조종 창이 여러 개입니다.");
      conn.pid = pid;
      conn.windows = tree;
    }
  }
  if (!conn.pid) throw std::runtime_error("Start the launch in the active pane of the Drone xterm.");
  for (Window window : conn.windows) {  // window마다 기존 xterm과 별도로 이벤트를 구독한다.
    XSelectInput(display, window, FocusChangeMask | KeyPressMask | KeyReleaseMask);
  }
  // 기본 레벨의 기호만 사용하므로 Shift+W도 W와 같은 물리 키로 인식한다.
  const std::map<KeySym, Key> symbols{{XK_w, Key::W},
                                      {XK_s, Key::S},
                                      {XK_a, Key::A},
                                      {XK_d, Key::D},
                                      {XK_q, Key::Q},
                                      {XK_e, Key::E},
                                      {XK_p, Key::P},
                                      {XK_Shift_L, Key::ShiftL},
                                      {XK_Shift_R, Key::ShiftR},
                                      {XK_Control_L, Key::CtrlL},
                                      {XK_Control_R, Key::CtrlR}};
  for (int code = 8; code < 256; ++code) {  // code로 X11의 사용 가능한 물리 키를 순회한다.
    const auto symbol = XkbKeycodeToKeysym(display, code, 0, 0);  // 첫 그룹의 기본 문자다.
    if (symbols.count(symbol)) conn.state.codes[code] = symbols.at(symbol);
  }
}

// 완전한 Connection 형식이 보이는 이 파일에서 소유 포인터를 파괴한다.
XtermInput::~XtermInput() = default;

// 창을 잠깐 벗어났다가 돌아와도 FocusOut 기록을 우선해 중립을 보낸다.
Input XtermInput::read() {
  auto &conn = *connection_;           // 직전 주기의 포커스와 키 상태를 이어받는다.
  auto *display = conn.display.get();  // 이벤트 큐와 키맵을 같은 서버에서 읽는다.
  const auto now = Clock::now();       // 시스템 시각 조정과 무관하게 pane 조회를 예약한다.
  if (now >= conn.next_check) {
    conn.visible = clients(conn.pane).count(conn.pid);
    conn.next_check = now + std::chrono::milliseconds(50);
  }
  bool active = conn.visible && conn.windows.count(conn.focus());  // 두 조건이 모두 필요하다.
  std::vector<Event> events;  // 한 주기의 물리 입력을 발생 순서대로 모은다.
  while (XPending(display)) {
    XEvent event;  // Xlib가 큐에서 꺼낸 이벤트 종류에 맞춰 공용체를 읽는다.
    XNextEvent(display, &event);
    if (event.type == FocusOut && event.xfocus.detail != NotifyInferior) active = false;
    if ((event.type == KeyPress || event.type == KeyRelease) && !event.xkey.send_event)
      events.push_back({event.type == KeyPress, event.xkey.keycode, event.xkey.time});
  }
  if (!active) {
    conn.state.deactivate();
    return {};
  }
  // 포커스 복귀 때만 서버에서 비트맵을 읽어 이미 누른 키의 자동 반복을 막는다.
  if (conn.state.activate_if_needed([&] {
        char bitmap[32];  // 키코드 256개를 한 비트씩 나타낸다.
        XQueryKeymap(display, bitmap);
        std::set<unsigned> blocked;                    // 실제 해제를 기다릴 코드만 모은다.
        for (unsigned code = 8; code < 256; ++code) {  // code의 몫은 바이트, 나머지는 비트 번호다.
          if (bitmap[code / 8] & (1 << (code % 8))) blocked.insert(code);
        }
        return blocked;
      }))
    return {};
  return conn.state.apply(events);
}

// 원래 설정을 복사해 Ctrl+C는 유지하고 Ctrl+S와 Ctrl+Z의 중단 동작을 막는다.
QuietTerminal::QuietTerminal() : fd_(open("/dev/tty", O_RDONLY | O_CLOEXEC)) {
  if (fd_ < 0 || tcgetpgrp(fd_) != getpgrp() || tcgetattr(fd_, &original_) < 0) {
    if (fd_ >= 0) close(fd_);
    throw std::runtime_error("Run keyboard control in the foreground of the Drone shell.");
  }
  auto settings = original_;  // 수정한 사본만 커널에 적용한다.
  settings.c_iflag &= ~IXON;
  settings.c_lflag &= ~(ECHO | ECHONL);
  settings.c_cc[VSUSP] = 0;
  if (tcsetattr(fd_, TCSAFLUSH, &settings) < 0) {
    close(fd_);
    throw std::runtime_error("터미널 설정 실패");
  }
}

// 남은 입력을 비우면서 원래 셸 설정을 복원하고 파일을 닫는다.
QuietTerminal::~QuietTerminal() {
  tcsetattr(fd_, TCSAFLUSH, &original_);
  close(fd_);
}

// 조종 중 입력한 문자를 제어 터미널에서 폐기한다.
void QuietTerminal::flush() const {
  if (tcflush(fd_, TCIFLUSH) < 0) throw std::runtime_error("터미널 입력 정리 실패");
}
}  // namespace flight
