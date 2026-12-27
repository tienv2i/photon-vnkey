## 1.7.0

- Thiết kế lại cửa sổ cài đặt theo dạng hộp thoại có thanh bên trái (**Chung**, **Quy tắc**, **Phím tắt**, **Gõ tắt**, **Ứng dụng**) và các nút **Mặc định / Hủy / Lưu** ở dưới cùng; tùy chọn gõ tắt và bảng chế độ theo ứng dụng có mục riêng.
- Cải thiện gõ trực tiếp trong **Konsole**, **Wine/WordCraft**, **WPS** và terminal **xterm.js**: xử lý surrounding text rỗng, gửi Backspace qua X11/XWayland khi cần và điều chỉnh thời gian chờ theo phản hồi của ô nhập; chặn gõ tắt nhiều dòng trong terminal và hủy commit đang chờ khi chuyển sang ô mật khẩu.

---

## 1.6.0

- Thêm gói `photon-vnkey-ibus` để gõ Telex và VNI trực tiếp qua IBus, không cần Fcitx5. Mặc định dùng Preedit. Có thể bật gõ trực tiếp cho ô nhập hỗ trợ xử lý phím đồng bộ và surrounding text.
- Thêm menu chọn Fcitx5 hoặc IBus trong `install.sh`. Hỗ trợ cài đặt, cập nhật, gỡ, xem trạng thái và đặt lại cấu hình có sao lưu.
- Thêm cửa sổ thiết lập riêng cho IBus. Cấu hình Fcitx5 hiện có được giữ nguyên.
- Sửa lỗi mất dấu tiếng Việt sau khi xóa từ/xóa vùng bôi đen trên Fcitx5: reset `commandLength` khi `Ctrl+BackSpace` xóa lệnh `/...`, xóa trạng thái từ đang soạn khi `BackSpace` trên vùng bôi đen không phải autocomplete, và đồng bộ `history` khi `Ctrl+BackSpace` sau dấu câu ở chế độ `Backspace`.

---

## 1.5.3

- Sửa vị trí dấu thanh cho Telex và VNI. Bật “Dấu kiểu mới” cho ra `hoà, khoẻ, thuỷ`. Tắt tùy chọn này cho ra `hòa, khỏe, thủy`.

---

## 1.5.2

- Gia cố thêm 4 trường hợp biên trên **GNOME Shell Overview > Search**:
  - Hỗ trợ đầy đủ dấu cách (`Space`), dấu `/` và `BackSpace` ngoài từ khi dùng chế độ `Preedit`.
  - Nhường phím `Esc` trong GNOME Shell để đóng/hủy Overview ngay thay vì đảo `RestoreKey` qua lại.
  - Xóa sạch trạng thái khi đóng Overview nhanh (< 150ms) để không dính chữ sang ứng dụng bên dưới.
  - Chặn `canvasFallback` chuyển nhầm GNOME Shell về `Mode::Backspace`.

---

## 1.5.1

- Sửa lỗi gõ tiếng Việt, rơi dấu cách (`Space`) và không xóa được bằng `BackSpace` trong **GNOME Shell Overview > Search** (dùng trực tiếp `SurroundingText` cho `ClutterText` nội bộ của GNOME Shell thay vì gửi `ForwardKeyEvent`, đồng thời commit trực tiếp dấu cách/số/dấu câu và xóa bằng `deleteSurroundingText`).

---

## 1.5.0

- Sửa lỗi mất dấu / xóa ngược chữ trên **Telegram** (Qt6 Wayland) và ứng dụng qua cầu `ibus` của GNOME Shell / `dbus` bằng cơ chế trì hoãn `commitString` sau `forwardKey(BackSpace)`, gộp sửa đổi khi gõ nhanh và xếp hàng phím điều khiển (`Enter`, `Shift+Enter`, `Ctrl+BackSpace`).
- Cải thiện tương thích trình duyệt và web editor:
  - Xử lý inline autocomplete trên **thanh địa chỉ (Omnibox)** của Chromium/Brave/Firefox: tự cộng `+1 BackSpace` khi sửa dấu để tránh lặp chữ (`tieê`/`toôi`), đồng thời nhường `BackSpace` đầu tiên để chỉ xóa phần gợi ý mà không xóa nhầm chữ vừa gõ.
  - Tự chuyển sang `Mode::Backspace` trên canvas editor (như **Google Docs** trên Firefox) khi `surroundingText` chỉ còn rỗng hoặc ký tự giữ chỗ (`\u200b`).
  - Bảo toàn từ đang gõ khi editor web (Draft.js, Lexical trên **Pinterest**, **Facebook**) phát `Reset`/`FocusOut` sau commit hoặc khi Firefox tạm tắt cờ `SurroundingText` trong ô tìm kiếm Facebook.
- Thiết kế lại **Cài đặt Photon VNKey** theo 3 tab (**Chung**, **Tùy chọn gõ**, **Phím tắt**) với cửa sổ rộng hơn (`600×500`).
- Thêm tùy chỉnh trực tiếp **5 phím tắt** (nhấn phím để gán, kèm nút Tắt và Về mặc định): **Ngắt từ**, **Xóa từ đang soạn**, **Khôi phục phím gốc / EN↔VI**, **Bật/tắt gõ tắt nhanh**, và **Đổi nhanh Telex ↔ VNI**.
- Thêm **Chế độ Vim** (`Tắt` / `Tự động (Terminal)` mặc định / `Luôn bật`): tự phát hiện `vi`/`vim`/`nvim` trong terminal, nhường phím lệnh ở Normal/Visual/Command-line và cho phép `Esc` thoát Insert mode trong 1 lần bấm mà không phá chữ tiếng Việt.

---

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
