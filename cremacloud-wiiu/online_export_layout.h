#pragma once
static const Rect online_settings_panel={168,132,670,303},
                  online_settings_viewport={173,140,644,285},
                  online_settings_info={180,181,630,40},online_settings_export={180,232,630,58},
                  online_settings_share={180,301,630,58},online_settings_cache={180,370,630,58},online_settings_status={180,479,630,61},
                  online_plan_window={64,45,726,390},online_plan_dump={85,116,684,63},
                  online_plan_active={85,187,684,63},online_plan_target={85,258,684,55},
                  online_plan_back={85,375,188,43},online_plan_confirm={478,375,291,43},
                  online_export_window={18,14,818,452},
                  online_export_hero={42,98,770,104},
                  online_export_detail={42,214,770,151},
                  online_export_busy_track={59,187,736,7},
                  online_export_result_edge={49,113,4,74},
                  online_export_action_box={526,415,286,42};

enum { ONLINE_DOC_TOP=140,ONLINE_DOC_H=285,ONLINE_DOC_END=550,ONLINE_DOC_RANGE=ONLINE_DOC_END-ONLINE_DOC_TOP-ONLINE_DOC_H };
static int online_doc_pos;static size_t online_doc_last=(size_t)-1;
static inline Rect online_setting_row(unsigned i){return i==0?online_settings_export:i==1?online_settings_share:online_settings_cache;}
