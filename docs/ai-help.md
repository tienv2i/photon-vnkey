# Khắc phục lỗi gõ trong GNOME Console (KGX)

Trên Arch Linux với GNOME Wayland, nếu Telex ở chế độ Backspace cho ra `tieêngếng` thay vì `tiếng`, kiểm tra gói `fcitx5-gtk` và biến `GTK_IM_MODULE` của chính KGX.

```bash
pacman -Q fcitx5-gtk
tr '\0' '\n' < "/proc/$(pgrep -n -x kgx)/environ" | grep '^GTK_IM_MODULE='
```

Chạy khi KGX đang mở. Nếu KGX chưa nhận `GTK_IM_MODULE=fcitx`, làm theo [hướng dẫn trong README](../README.md#gõ-trực-tiếp-trong-gnome-console-kgx-trên-arch-linux). Sau khi mở lại KGX, kiểm tra lại biến và thử gõ. Dòng `frontend:ibus` trong log Fcitx5 có thể là giao tiếp qua GNOME Shell.
