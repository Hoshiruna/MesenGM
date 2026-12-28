#pragma once
#include <Pc98Hardware.h>

#ifdef __cplusplus
extern "C" {
#endif

// 初期化
void nevent_allreset(void);

// 最短イベントのセット
void nevent_get1stevent(void);

// 時間を進める
void nevent_progress(void);



// イベントの追加
void nevent_set(NEVENTID id, SINT32 eventclock, NEVENTCB proc, NEVENTPOSITION absolute);
void nevent_setbyms(NEVENTID id, SINT32 ms, NEVENTCB proc, NEVENTPOSITION absolute);

// イベントの削除
void nevent_reset(NEVENTID id);
void nevent_waitreset(NEVENTID id);

// イベントの動作状態取得
BOOL nevent_iswork(NEVENTID id);

// イベントコールバックの強制実行（注:既存の待ちイベントの無効化は行われない）
void nevent_forceexecute(NEVENTID id);

// イベント実行までのクロック数の取得
SINT32 nevent_getremain(NEVENTID id);

// NEVENTの強制脱出
void nevent_forceexit(void);

void nevent_changeclock(UINT32 oldclock, UINT32 newclock);

#ifdef __cplusplus
}
#endif
