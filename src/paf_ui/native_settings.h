/* GPL-3.0-only. Firmware app_settings_plugin adapter. */
#ifndef VT_NATIVE_SETTINGS_H
#define VT_NATIVE_SETTINGS_H
#include <paf.h>
struct VtSettingChoice {
    const char *label;
    int command;
};
struct VtSettingList {
    const char *title;
    const VtSettingChoice *choices;
    unsigned count;
    int selected;
};
struct VtSettingsAbout {
    const char *title;
    const char *body;
    // Tapping the body text unlock_taps times in one visit closes Settings
    // with unlock_command (the hidden Debug menu). 0 = no unlock.
    unsigned unlock_taps;
    int unlock_command;
};
enum { VT_SETTINGS_FAILED = -1 };
typedef void (*VtSettingsClosed)(int command);
// Call once at startup, after the PAF framework/resource plugin exists.
void vt_settings_begin(const unsigned *preference_sizes = nullptr, unsigned count = 0);
// A picker closes after a selection. Persistent preference rows report
// changes through changed and leave their parent settings page open.
bool vt_settings_open(const char *title, const char *description,
                      const VtSettingChoice *actions, unsigned action_count, VtSettingsClosed closed,
                      const VtSettingList *lists = nullptr, unsigned list_count = 0,
                      VtSettingsClosed changed = nullptr, const VtSettingsAbout *about = nullptr);
bool vt_settings_active();
const char *vt_settings_error();
void vt_settings_close();
void vt_settings_update();
paf::Plugin *vt_settings_resources();
#endif
