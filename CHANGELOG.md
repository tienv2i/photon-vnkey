## 1.4.0

- Thêm **Line History Stack**: xóa lùi bằng `BackSpace` qua khoảng trắng/dấu câu để quay lại bỏ dấu, đổi dấu, sửa chữ hoặc bấm `Esc` khôi phục phím gốc cho các từ trước đó trên cùng dòng (hỗ trợ đồng nhất trên `SurroundingText`, `Backspace` và `Terminal`, đồng bộ với `Ctrl+Backspace`).
- Sửa lỗi mất dấu ở ký tự đầu tiên (`owr` → `ơr`) trong các trình soạn thảo `contenteditable` của Chromium (như khung chat Gemini) trên GNOME Wayland khi `BackSpace` làm rỗng ô nhập và phát `Reset`/`FocusOut`/`FocusIn` thoáng qua.

---

## 1.3.0

- Thêm chế độ gõ **Tự động** (`SurroundingText` → `Backspace`/`Terminal` → `Preedit`) bên cạnh 3 chế độ thủ công, tránh lỗi `|||` trên Brave/Chromium qua cầu `ibus` của GNOME Shell.
- Thêm tùy chọn **Tự khôi phục từ tiếng Anh** (`AutoRestore`), **Ctrl+Backspace xóa từ** liên tiếp (`CtrlBackspace`), **Giữ chữ Preedit khi bấm chuột** (`CommitOnReset`), và nâng cấp phím `Esc` chuyển đổi qua lại EN ↔ VI kể cả sau khi bấm Backspace.
- Cải thiện độ ổn định trong GNOME Console (KGX) với `fish` và ứng dụng TUI (gộp mã xóa + chữ thay thế trong một lần commit, tránh mất từ đang gõ khi terminal vẽ lại con trỏ).

---

## 1.2.0

- Sửa lỗi gõ `tieengs` ra `tieêngếng` trong GNOME Console (KGX) trên Wayland. Photon dùng preedit khi terminal không nhận mã xóa qua GNOME Shell.
- Để gõ trực tiếp trong KGX, xem [hướng dẫn đặt `GTK_IM_MODULE=fcitx`](https://github.com/tienv2i/photon-vnkey/blob/v1.2.0/README.md#gõ-trực-tiếp-trong-gnome-console-kgx-trên-arch-linux).

---

## 1.1.0-beta

Bản thử nghiệm hỗ trợ đa bản phân phối Linux với gói cài đặt sẵn cho Fedora/RHEL (`.rpm`), Arch Linux (`.pkg.tar.zst`) và Debian/Ubuntu (`.deb`).

- Khôi phục chế độ **Backspace** làm mặc định.
- Chuyển thẳng lệnh gạch chéo (ví dụ `/status`) qua terminal trước khi nhấn Enter.
- Thêm phím ngắt từ **`Ctrl_L`** (không ảnh hưởng tổ hợp phím `Ctrl+...` hay `Ctrl_R`).
- Tối ưu hệ thống build và smoke test cho nhiều bản phân phối Linux (`lib`, `lib64`, `lib/<arch>-linux-gnu`).
- Thêm bộ đóng gói `.rpm`, `.pkg.tar.zst`, `.deb`, GitHub Actions tự động build và script cài đặt một dòng `install.sh`.

### Cài đặt nhanh

```bash
curl -fsSL https://raw.githubusercontent.com/tienv2i/photon-vnkey/main/install.sh | bash
```

Hoặc tải trực tiếp gói `.rpm`, `.pkg.tar.zst`, `.deb` cùng `SHA256SUMS` trong mục Assets bên dưới.

---

## 1.0.0-beta

Bản thử nghiệm đầu tiên của Photon VNKey dành cho Fcitx5 trên Linux, đã kiểm thử trên Fedora 45 với GNOME Wayland.

- Gõ Unicode bằng Telex hoặc VNI. Fcitx5 quản lý việc chuyển bàn phím.
- Gõ trực tiếp hoặc gạch chân theo ứng dụng. Giữ chế độ soạn tạm khi ứng dụng không cung cấp văn bản quanh con trỏ, kể cả Codex chạy trong Ptyxis.
- Gõ tắt do người dùng định nghĩa, có tùy chọn phân biệt chữ hoa và chữ thường.
- Cài đặt GTK gọn nhẹ và menu **pv** trên desktop.
- Không tự sửa, dự đoán hay học từ.
