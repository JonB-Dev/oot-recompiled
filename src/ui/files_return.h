#pragma once

// WHAT COMING BACK TO YOUR FILES KEEPS (found 2026-12-03, reviewing the saves folder's merge). The
// Uninstall button arms on its first press and acts on its second, so an armed press never survives
// leaving the page: coming back must not find it half pressed. The saves folder's confirm step,
// raised from the page's Change button, keeps the focus on Change when it returns. The first version
// of that kept everything for every question that returned to the page, so the window's close
// question answered No brought the page back with "Yes, uninstall" armed and lit, one press away.
namespace oot::ui::shell {

    // The page entered from another screen. The arm always goes; the focus goes back to the first
    // row unless the screen before was the saves folder's confirm step raised from this page.
    void return_to_files(bool& remove_armed, int& focus, bool& change, bool from_saves_confirm);

    // The rule's answers, no window (--files-return-selftest).
    int files_return_selftest();

}
