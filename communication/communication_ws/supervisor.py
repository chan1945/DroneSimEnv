# 실기체에서 두 Pixhawk UART의 연결 상태에 따라 통신 프로세스를 개별 관리합니다.
import os
import signal
import stat
import subprocess
import threading

# 두 감시 스레드가 종료 요청을 함께 받는 이벤트입니다.
shutdown = threading.Event()


# 별칭을 따라가 사용 가능한 문자 장치의 파일과 장치 번호를 식별합니다.
def device_id(path):
    try:
        # 장치 노드가 같은 이름으로 다시 생성돼도 inode와 변경 시각으로 구별합니다.
        info = os.stat(path)
        if stat.S_ISCHR(info.st_mode) and os.access(path, os.R_OK | os.W_OK):
            return info.st_dev, info.st_ino, info.st_rdev, info.st_ctime_ns
    except OSError:
        pass
    return None


# name으로 로그를 구분하고 path가 바뀌면 해당 command만 다시 실행합니다.
def supervise(name, path, command):
    while not shutdown.is_set():
        print(f"[{name}] Waiting for {path}")
        while not shutdown.is_set():
            # 실행 전 장치 식별값을 저장해 분리나 교체를 감지합니다.
            identity = device_id(path)
            if identity:
                break
            shutdown.wait(0.2)
        if shutdown.is_set():
            return
        print(f"[{name}] Starting", *command)
        try:
            # process로 자식의 종료를 감지하고 분리 시 해당 자식만 회수합니다.
            with subprocess.Popen(command) as process:
                while process.poll() is None and not shutdown.wait(0.2):
                    if device_id(path) != identity:
                        print(f"[{name}] Device changed")
                        break
                if process.poll() is None:
                    process.terminate()
                    try:
                        process.wait(timeout=3)
                    except subprocess.TimeoutExpired:
                        process.kill()
                        process.wait()
                print(f"[{name}] Exited with code {process.returncode}")
        # error에 담긴 실행 실패 원인을 기록한 뒤 재시도합니다.
        except OSError as error:
            print(f"[{name}] {error}")
        if device_id(path) == identity:
            shutdown.wait(1)


# 종료 신호를 등록하고 UART별로 독립된 감시 스레드를 실행합니다.
def main():
    # 각 종료 신호를 공통 이벤트로 전달합니다.
    for sig in (signal.SIGTERM, signal.SIGINT):
        signal.signal(sig, lambda *_: shutdown.set())

    # 두 지상국이 공유하는 UDP 목적지 포트를 환경에서 읽습니다.
    port = int(os.getenv("MAVLINK_PORT") or "14550")
    if not 1 <= port <= 65535:
        raise ValueError("MAVLINK_PORT must be between 1 and 65535")
    # 호스트 /dev/pixhawk_mavlink를 마운트된 경로에서 엽니다.
    mavlink = "/host-dev/pixhawk_mavlink"
    # 호스트 /dev/pixhawk_dds를 마운트된 경로에서 엽니다.
    dds = "/host-dev/pixhawk_dds"
    # 각 통신 이름과 장치 별칭을 921600 bps 실행 명령에 연결합니다.
    services = [
        ("MAVLink", mavlink, ["mavlink-routerd", "-e", f"100.73.40.80:{port}",
                              "-e", f"100.71.165.38:{port}", f"{mavlink}:921600"]),
        ("DDS", dds, ["MicroXRCEAgent", "serial", "-D", dds, "-b", "921600"]),
    ]
    # 서비스별 인수를 독립 스레드에 전달해 장치 대기가 서로를 막지 않게 합니다.
    workers = [threading.Thread(target=supervise, args=service) for service in services]
    # 각 감시 스레드를 시작해 두 UART를 동시에 감시합니다.
    for worker in workers:
        worker.start()
    while all(worker.is_alive() for worker in workers):
        if shutdown.wait(0.5):
            break
    else:
        shutdown.set()
        raise SystemExit(1)
    # 각 감시 스레드가 자식 프로세스를 회수할 때까지 기다립니다.
    for worker in workers:
        worker.join()


if __name__ == "__main__":
    main()
