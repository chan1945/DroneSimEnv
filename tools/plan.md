실기체 빌드를 위해 communication 컨테이너 작업을 할것 입니다.

실기체에서 실행시엔 mvlink router 가 실행되야 합니다.
기존 실기체에서만 사용하던 컨테이너를 참고하십시오 ---> /home/gnu01/drone_communication
지상국 목록은 /home/gnu01/drone_communication 에 있는 것과 같습니다.

usb to uart 보드 별칭 또한
mavlink_router ----->  /dev/pixhawk_mavlink
uXRCE-DDS Agent ----------> /dev/pixhawk_dds
으로 같으며
두 UART 모두 921600 bps 입니다.

시뮬레이션 실행시엔 기존과 같이 dds 만 실행되어야 합니다.
