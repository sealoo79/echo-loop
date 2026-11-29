#ifndef SESSION_H
#define SESSION_H

/* 다음 틱 시각을 지금부터 다시 맞춘다 */
void session_timing(void);

/* 진행 상황 저장. 실패하면 이후 저장을 멈추고 0 */
int session_checkpoint(void);

void session_enter_map(int n);
void session_start_new(void);
void session_set_no_fork(int enabled);
void session_stop_echoes(void);
void session_resume(void);
void session_rewind_to(int r);
void session_replay_stage(void);

/* 플레이 중 현재 회차를 끝낸다. 남은 입력은 대기로 저장한다. */
void session_end_round(void);

/* 한 틱 진행 (플레이·리플레이 중) */
void session_tick(void);

#endif
