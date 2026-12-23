#pragma once
#include "debug_session.h"
enum { UI_DEBUG_SETTINGS_TILE=11, UI_DEBUG_PAGE=25, UI_CLOUD_DEBUG=-1830, DBG_SCROLL_BASE=1000 };
typedef struct {bool previous,preview,detail,oldest;CcDbgEvent selected_event;unsigned filter,offset,focus;unsigned generation;int state; CcDbgWindow window;} CcDebugView;
unsigned cc_debug_generation(void);
bool cc_debug_verbose(void);
void cc_debug_set_verbose(bool enabled);
bool cc_debug_view(CcDebugView *v);
bool cc_debug_freeze(CcDebugView *v);
bool cc_debug_export(int action);
int cc_debug_result(char *path,size_t pc,char *name,size_t nc);

