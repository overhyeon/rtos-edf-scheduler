# 소형 선점형 RTOS 스케줄러 (EDF 구현)

시스템소프트웨어 과제 3-1 제출용 코드입니다.
CPUlator RISC-V DE10-Lite (`https://cpulator.01xz.net/?sys=rv32-de10-lite`) 환경의 C 에디터에 `edf_sched.c`를 그대로 붙여 넣어 실행할 수 있습니다.

## 주요 수정 내용
- `tcb_t`: 현재 작업의 절대 마감 틱을 저장하는 `deadline` 필드 추가
- `create_task()`, `release_tasks()`: 첫 작업 및 새 주기 도래 시 절대 마감(`deadline`) 갱신
- `higher_prio()`: 주기 비교(RM)에서 절대 마감 비교(EDF)로 변경

## 실행 방법
1. CPUlator (`rv32-de10-lite`)에서 Language를 **C**로 변경
2. `edf_sched.c` 전체를 붙여 넣기
3. Settings → Debugging Checks 5개 항목 해제
4. `Compile and Load (F5)` → `Continue (F3)` 실행
