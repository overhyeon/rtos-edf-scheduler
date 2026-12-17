# 소형 선점형 RTOS 스케줄러 (EDF 구현)

시스템소프트웨어 과제 3-1 제출용 코드입니다.
CPUlator RISC-V DE10-Lite (`https://cpulator.01xz.net/?sys=rv32-de10-lite`) 환경의 C 에디터에 그대로 붙여 넣어 실행할 수 있습니다.

## 파일 구성
- `edf_sched.c`: 제공된 RM 스케줄러를 EDF(Earliest Deadline First) 방식으로 수정한 단일 실행 파일
  - `tcb_t`에 `deadline` 추가
  - `create_task()`, `release_tasks()`에서 절대 마감 틱 갱신
  - `higher_prio()`를 절대 마감 비교 기준으로 수정
- `priority_inversion/rm_priority_inheritance_v2.c`: 추가 검증용 우선순위 역전 및 우선순위 상속(`ENABLE_PI` 0/1) 비교 실험 코드

## 실행 방법
1. CPUlator (`rv32-de10-lite`)에서 Language를 **C**로 변경
2. `edf_sched.c` 전체를 붙여 넣기
3. Settings → Debugging Checks 5개 항목 해제
4. `Compile and Load (F5)` → `Continue (F3)` 실행
