// The mouse wheel turns the pages of the paged menus (wheel_pages.cpp).
#pragma once

namespace wheel_pages {

// A menu with more than one page takes input this frame. While one does, the
// wheel is its own and leaves the camera's zoom alone. Called every frame.
void MenuUp();
// The next page turn the wheel asked for: 1 next (wheel down), -1 previous
// (wheel up), 0 none. One per notch.
int Take();
// Whether Take has a turn to give.
bool Pending();

}  // namespace wheel_pages
