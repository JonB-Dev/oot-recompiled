#pragma once

#include <string>
#include <vector>

#include "main/input_bindings.h"
#include "ui/models/rows_model.h"

// The controls document's model: the rows it shows for the device it is showing, and the
// actions the shell applies to them. It reads and writes the bindings through
// main/input_bindings.h and asks the device layer (main/input.h) about pads and captures, and
// holds no RmlUi state of its own, so the document's behavior can be read without a renderer.
// Called on the render thread by the shell; every write goes through the model's live set,
// which is swapped whole, and the file, which one writer holds at a time.
namespace oot::ui::controls {

    enum class RowKind { Device, Binding, Deadzone, GyroAim, GyroLook, GyroSensitivityX, GyroSensitivityY, GyroAxes, Rumble, Reset };

    struct Row {
        RowKind kind = RowKind::Binding;
        oot::input::GameInput input = oot::input::GameInput::A;
    };

    // Re-read the pads and rebuild the rows. Called when the document opens and whenever a pad
    // comes or goes. The selected device is kept when it is still there; when the selected pad has
    // gone (pulled out while the page is open), the device in use is selected instead, or the
    // keyboard (the user, 2026-10-13: "if the user switched to the screen with controller but then
    // the controller becomes disconnected, it WOULD switch while they view the page").
    void refresh();

    // THE DEVICE IN USE, SELECTED AS THE PAGE OPENS (the user, 2026-10-13: "have the device
    // selection be what the user is currently using when they navigate to it ... it must only
    // affect the selection before navigating to it"): the pad by SDL's instance id, or the
    // keyboard for -1 (the keyboard or the mouse in use). Called once, on the way in; input on the
    // page never calls it.
    void select_in_use(int pad_instance);

    // The keyboard, then every connected pad by slot.
    int device_count();
    int device();
    std::string device_name(int index);
    bool device_is_pad(int index);
    bool device_is_raw(int index);
    // True when the pad identifies as an Xbox 360 controller (vendor 045e, product 028e), which
    // on this machine is almost always a real pad behind a layer (DS4Windows, Steam Input) that
    // presents a virtual Xbox 360 pad and hides the buttons the real one has and that one does
    // not: the touchpad, the PS button unless mapped. Read from SDL's GUID, whose bytes 4 to 5
    // are the vendor and 8 to 9 the product, little endian, as hex digits 8 to 11 and 16 to 19.
    bool device_through_layer(int index);

    int row_count();
    Row row(int index);
    std::string row_label(int index);

    // A binding row's slot (0 or 1) by its human name, "unbound" when empty; the other rows'
    // value: the device's name, the deadzone as a percentage, on or off, nothing for reset.
    std::string row_value(int index, int slot);

    // IS THIS BINDING BEING IGNORED RIGHT NOW, and why.
    //
    // The four C buttons sit on the right stick by default, and the free camera takes the right
    // stick while it is on, so those four are silent whenever it has the stick (the device layer
    // skips them; `set_right_stick_held_by_camera`). Nothing on screen said so, and a binding
    // that is plainly listed and does nothing reads as a broken program.
    //
    // It is SAID rather than PREVENTED, on the user's instruction (2026-09-27: "rather than
    // disabling just put a notice that they wouldn't be used. But this way users can still set
    // it", "So when they disable free cam they don't need to rebind"). Refusing the binding
    // would mean anybody turning free aim off had to go and set the four C buttons up again,
    // which is a worse trade than a line of text.
    bool slot_idle(int index, int slot);

    // One line for whatever is currently being ignored, empty when nothing is. Shown under the
    // rows, so the reason sits next to the thing it explains.
    std::string idle_note();

    // A BADGE BESIDE A BINDING THAT DOES NOTHING YET (the user, 2026-10-09: "a badge next to the photo
    // mode and video mode settings ... notifying users that those settings won't work until photo
    // mode or video recording is turned on, and then dynamically hide that once those modes are
    // on"). The program's own controls that a settings row switches on (Screenshot, Record video,
    // Pause video, Photo mode) say which row, while that row is Off; empty otherwise, and for every
    // other row. Read whenever the rows are drawn, so turning the row On takes it away.
    std::string row_badge(int index);

    // A SECTION OF ITS OWN (the user, 2026-10-09: "a dedicated section within the controls panel,
    // like after a divider, because those would explicitly ... be controlled within photo mode"):
    // the name of the section row `index` begins (Photo mode, at its toggle, with its camera's
    // rows after it), empty for every other row. Its badge stands on the divider, not on each row:
    // the setting it needs while that is Off, empty once it is On.
    std::string section_before(int index);
    std::string section_badge(int index);

    // Left and right. The device row cycles, the deadzone steps by five, rumble toggles, and
    // the change is saved. Returns true when something changed.
    bool nudge(int index, int direction);

    // THE ROWS THAT ARE NOT BINDINGS, drawn by the settings rows' template (rows_model.h) so they
    // look and step as a settings row does (the user, 2026-11-21: "they need to look and use the
    // same control styles as the settings page"): the device above the bindings, and a pad's stick
    // deadzone and rumble and the reset below them. Each row's n is its index here, so its row-,
    // prev-, next- and pick- ids name the row nudge and the shell's clicks take.
    std::vector<rows::Row> top_views();
    std::vector<rows::Row> foot_views();

    // THE HEADING AFTER THE BINDINGS (the owner, 2026-12-03: "stick deadzone, gyro settings and rumble
    // all fall under photo mode because no separation was build"): the first row below them gets a
    // divider naming what they belong to, Controller on a pad and Keyboard on the keyboard, so none
    // reads as part of the Photo mode section above. Used by foot_views and the rows dump.
    void head_foot(std::vector<rows::Row>& foot, bool pad);
    // The heading's check, run by --controls-selftest: 0 when it is right on both kinds of device.
    int foot_selftest();

    // The same rows from given values, for the rows dump the layout check reads.
    rows::Row device_view(int n, const std::string& name, int device, int count);
    rows::Row deadzone_view(int n, int percent);
    // GYRO AIMING (main/gyro.h), for a pad with a gyroscope: on or off, and while on Gyro look (C up's
    // looking turned too), its sensitivity left and right and up and down (the kind says which), and
    // its axes.
    rows::Row gyro_view(int n, bool on);
    rows::Row gyro_look_view(int n, bool on);
    rows::Row gyro_sensitivity_view(int n, RowKind which, int percent);
    rows::Row gyro_axes_view(int n, int axes);
    rows::Row rumble_view(int n, bool on, bool motor);
    rows::Row reset_view(int n);

    // Enter on a binding row arms the device layer's capture for that slot: the next press on
    // this device binds it, and the device layer saves. False for the other rows.
    bool begin_capture(int index, int slot);
    std::string capture_title(int index, int slot);
    // After a capture binds: "Bound to <name>", and the controls the key or button was taken off so
    // no press does two things (the user, 2026-11-22), as ", taken off C down".
    std::string bound_line(int index, int slot);

    // Delete on a binding row. The menu input keeps its last keyboard binding, so the
    // application can always be reached; false says the clear was refused for that reason.
    bool clear(int index, int slot);

    // Enter on the reset row: the device's defaults (the keyboard's keys, the standard pad
    // layout, nothing at all for a pad SDL has no mapping for), saved.
    void reset_defaults();

    // The startup hint's two lines, from the live bindings each time: the keyboard's menu key
    // by name, and the first pad's menu button when a pad is connected.
    void menu_shortcut(std::string& lead, std::string& note);

} // namespace oot::ui::controls
