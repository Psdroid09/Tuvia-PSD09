#include <cassert>

struct Widget {
    bool visible = true, active = true;
    void SetPos(float, float, float) {}
    void SetActivate(bool value) { active = value; }
    void Show() { visible = true; }
    void Hide() { visible = false; }
};
struct Pane { Widget *root; int category; };
struct Flight { bool active; } home_flight;
struct Feed { int count; } feed{3};
Widget widgets[2], home_widget;
Widget *home = &home_widget;
Pane home_panes[2] = {{&widgets[0], 0}, {&widgets[1], 0}};
enum class SavedPage { Closed, Playlist };
SavedPage saved_page;
int home_front, home_destination, pager_target = -1, category_error_pending;
const int account_destination = 4;
bool channel_visible, shorts_visible, search_covered, footer;
bool category_error[1] = {true};
float pager_offset;
int vt_home_flight_destination(Flight *) { return 1; }
void set_home_front(int index) { home_front = index; }
void clear_home_transit(int) {}
bool search_results_active() { return search_covered; }
Feed &home_videos() { return feed; }
void label(Widget *, const char *, const char *) {}
enum VtStringId { S_ERR_LOAD_VIDEOS };
const char *vt_str(VtStringId) { return "Unable to load videos."; }
void home_footer(bool visible) { footer = visible; }

// FUNCTION_UNDER_TEST

int main() {
    for (int repeat = 0; repeat < 100; ++repeat) {
        for (int state = 0; state < 32; ++state) {
            home_front = 0;
            home_destination = state & 1 ? 4 : state & 16 ? 0 : 1;
            channel_visible = state & 2;
            shorts_visible = state & 4;
            saved_page = state & 8 ? SavedPage::Playlist : SavedPage::Closed;
            search_covered = state & 16;
            home_flight.active = repeat % 2;
            pager_target = -1;
            for (auto &widget : widgets) widget.visible = widget.active = true;
            finish_home_settle();
            const bool expected = state == 0;
            assert(widgets[home_front].visible == expected);
            assert(widgets[home_front].active == expected);
            assert(!widgets[1 - home_front].visible && !widgets[1 - home_front].active);
            assert(footer == expected);
        }
    }
}
