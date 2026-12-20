# Khắc phục lỗi gõ trong GNOME Console (KGX)

Trên Arch Linux với GNOME Wayland, nếu Telex ở chế độ Backspace cho ra `tieêngếng` thay vì `tiếng`, kiểm tra gói `fcitx5-gtk` và biến `GTK_IM_MODULE` của chính KGX.

```bash
pacman -Q fcitx5-gtk
tr '\0' '\n' < "/proc/$(pgrep -n -x kgx)/environ" | grep '^GTK_IM_MODULE='
```

Chạy khi KGX đang mở. Nếu KGX chưa nhận `GTK_IM_MODULE=fcitx`, làm theo [hướng dẫn trong README](../README.md#gõ-trực-tiếp-trong-gnome-console-kgx-trên-arch-linux). Sau khi mở lại KGX, kiểm tra lại biến và thử gõ. Dòng `frontend:ibus` trong log Fcitx5 có thể là giao tiếp qua GNOME Shell.

Trên X11, nếu KGX hiện nguyên `tieengs`, mở tab mới bằng `Ctrl+Shift+T`, quay lại tab cũ rồi chọn lại Photon VNKey. Nếu đang thu log D-Bus trong phiên thử, kiểm tra xem KGX có gửi `FocusIn` và `ProcessKeyEventBatch` tới Fcitx5 sau khi chuyển tab hay không.

## Chrome và Code - OSS trên Sway

Thoát hẳn app rồi chạy với `--ozone-platform=wayland --enable-wayland-ime --wayland-text-input-version=3`. Kiểm tra Fcitx5 đã nạp `wayland` và `waylandim`. Chạy lệnh sau trong terminal rồi chuyển focus sang ô nhập của app và chọn Photon VNKey trước khi hết thời gian chờ.

```bash
sleep 5 && fcitx5-remote -n
```

Nếu kết quả là `photon-vnkey`, thử gõ `tieengs` bằng Telex. Nếu kết quả trống, kiểm tra kết nối giữa app, compositor và Fcitx5 trước khi kiểm tra quy tắc đặt dấu.
