# Lab3 개인 실습

실습 2~9번의 C 소스와 재현 명령입니다. Alpine Linux 3.23.0과 GCC 15.2.0에서 실습 2~7번을 빌드하고 verify.py로 실행을 검증했습니다. GTK 3 프로그램은 그래픽 환경과 개발 패키지가 필요합니다.

## Ubuntu에서 준비

```bash
sudo apt update
sudo apt install build-essential git gdb pkg-config libgtk-3-dev curl python3
make
```

## 항목별 실행

| 실습 | 명령 |
| --- | --- |
| 2. 쓰레드 생성·종료 | ./thread_demo |
| 3. 2개 생산자·2개 소비자 | ./bounded_buffer |
| 4. 부모·자식 교대 | ./alternate |
| 5. TCP 에코 | 첫 터미널 ./tcp_echo server, 둘째 터미널 ./tcp_echo client 'hello socket' |
| 6. 채팅 | 첫 터미널 ./chat server, 나머지 두 터미널에서 각각 ./chat client |
| 7. HTTP·CGI | ./http_server, 다른 터미널에서 아래 curl 명령 |
| 8. GTK 버튼 | ./gui_demo 후 Click me 클릭 |
| 9. GTK 파일 편집기 | ./editor sample.txt 후 내용 수정 및 Save As로 edited.txt 저장 |

```bash
curl -i http://127.0.0.1:8080/
curl -i -d 'message=hello' http://127.0.0.1:8080/submit
curl -i 'http://127.0.0.1:8080/cgi-bin/echo?name=lab3'
curl -i -d 'message=hello' http://127.0.0.1:8080/cgi-bin/echo
curl -i http://127.0.0.1:8080/missing
```

프로그램 파일이 있는 디렉터리에서 실행합니다. 에코 서버는 1개 연결을 처리한 뒤 종료합니다. 채팅과 HTTP 서버는 Ctrl+C로 종료합니다. 모든 서버는 로컬 주소에만 바인딩합니다.

## 검증 및 캡처

GUI가 없는 리눅스에서는 make core와 python3 verify.py를 실행해 쓰레드와 소켓 항목을 검증합니다. 그래픽 세션에서 sh run_gui.sh를 실행하면 GTK 클릭 동작 및 파일 편집의 결과를 logs/ 아래에 저장하도록 구성되어 있습니다. 일반 사용에서는 ./gui_demo와 ./editor를 직접 실행합니다.

GitHub 제출에는 소스와 Makefile, README.md, sample.txt를 사용합니다. 실행 파일과 생성된 logs/는 .gitignore에 들어 있습니다.

## 10. 팀 과제 · GTK 메신저

1. \`make -C team\`으로 서버와 클라이언트를 빌드합니다.
2. 첫 터미널에서 \`./team/messenger_server\`를 실행합니다.
3. 다른 두 터미널에서 \`./team/messenger_client Alice lab3\`, \`./team/messenger_client Bob lab3\`로 같은 채팅방에 접속합니다.
4. 메시지를 입력하고 Send를 누릅니다. Send File로 파일을 보내면 수신자 폴더 \`received-사용자명/\`에 저장됩니다.

서버는 6번 채팅에서 사용한 TCP와 select() 방식을 활용합니다. 같은 방에 속한 사용자끼리만 메시지와 파일을 받습니다. 사용자 이름과 방 이름은 영문자, 숫자, 밑줄, 하이픈을 사용합니다. 파일 전송 한도는 64 KiB이며 서버는 127.0.0.1의 5003번 포트에서 접속합니다.

\`make -C team messenger_server && python3 team/verify.py\`로 서버의 방·사용자 등록, 채팅, 파일 전송을 테스트합니다. GTK와 가상 화면을 사용할 수 있으면 \`xvfb-run -a python3 team/verify.py --gui\`로 GTK 클라이언트와 파일 저장까지 검증합니다.

## Ubuntu 자동 검증

GitHub Actions의 Verify Lab3 on Ubuntu에서 콘솔 실습, GTK, 팀 과제를 실행합니다. 실행이 끝나면 해당 실행의 lab3-execution에서 로그와 캡처를 확인할 수 있습니다.
