<p align="center">
  <img src="data/icons/hicolor/scalable/apps/local.photon.VNKey.Settings.svg" width="80" alt="Biểu tượng Photon VNKey">
</p>

<h1 align="center">Photon VNKey</h1>

<p align="center">
  Bộ gõ tiếng Việt Unicode gọn nhẹ cho <strong>Fcitx5</strong> trên Linux (Wayland &amp; X11).<br>
  Gõ trực tiếp không gạch chân với Telex hoặc VNI — không tự sửa chính tả, không đoán từ.
</p>

<p align="center">
  <a href="https://github.com/tienv2i/photon-vnkey/releases">Tải bản phát hành</a> ·
  <a href="CHANGELOG.md">Thay đổi</a> ·
  <a href="NOTICE">Bản quyền &amp; Ghi nhận</a> ·
  <a href="https://github.com/tienv2i/photon-vnkey/issues">Báo lỗi</a>
</p>

---

## Tính năng chính

- **Gõ trực tiếp (Telex &amp; VNI):** chế độ **Tự động** tự chọn chiến lược phù hợp theo từng ứng dụng (`SurroundingText`, `Backspace`, `Terminal` hoặc `Preedit`) mà không cần cấu hình biến môi trường `GTK_IM_MODULE` / `QT_IM_MODULE`.
- **Tương thích tốt trên GNOME Wayland &amp; ứng dụng thực tế:**
  - Trì hoãn `commitString` sau `BackSpace` trên cầu `ibus` / `dbus` giúp **Telegram (Qt6 Wayland)**, **Google Docs**, **Firefox**, **Brave/Chromium**, **Facebook**, **Pinterest** và **Gemini** gõ tiếng Việt ổn định, không mất dấu hay dính chữ khi gõ nhanh + `Enter`.
  - Xử lý inline autocomplete trên **thanh địa chỉ (Omnibox)**: không bị lặp nguyên âm (`tieê`/`toôi`), và phím `BackSpace` đầu tiên chỉ xóa phần gợi ý mà giữ nguyên URL bạn vừa gõ.
  - Hỗ trợ terminal (`KGX`, `Ptyxis`, `Alacritty`, `Kitty`...) và gửi thẳng lệnh gạch chéo (`/status`) trước `Enter`.
- **Xóa lùi sửa từ trước (Line History):** bấm `BackSpace` qua khoảng trắng hoặc dấu câu để quay lại bỏ dấu, đổi dấu hoặc bấm `Esc` khôi phục phím gốc cho các từ trước đó trên cùng một dòng.
- **Chế độ Vim:** tự nhận diện `vi` / `vim` / `nvim` / `view` / `vimdiff` trong terminal (hoặc bật toàn cục cho VS Code Vim, Zed, Neovide...). Tự nhường phím lệnh ở Normal/Visual/Command-line (`dd`, `ee`, `ciw`, `:wq`) và thoát Insert mode trong 1 lần bấm `Esc` mà không phá chữ tiếng Việt.
- **Tùy chỉnh 5 phím tắt trực tiếp:** bấm để gán phím đơn (kể cả `Ctrl trái`, `Shift phải`, `Alt phải`) hoặc tổ hợp phím, kèm nút tắt và đặt lại mặc định.
- **Gõ tắt &amp; Theo ứng dụng:** tự định nghĩa bảng viết tắt (ví dụ `ko` → `không`) và chọn chế độ gõ riêng cho từng ứng dụng khi cần.

## Giao diện cài đặt

Mở bằng biểu tượng **pv** trên thanh trạng thái Fcitx5, từ menu ứng dụng, hoặc chạy `fcitx5-photon-vnkey-settings`:

<table>
  <tr>
    <td align="center"><strong>Tab Chung</strong></td>
    <td align="center"><strong>Tab Quy tắc</strong></td>
    <td align="center"><strong>Tab Phím tắt</strong></td>
  </tr>
  <tr>
    <td><img src="docs/settings.png" width="280" alt="Tab Chung của Photon VNKey"></td>
    <td><img src="docs/settings-typing.png" width="280" alt="Tab Quy tắc của Photon VNKey"></td>
    <td><img src="docs/settings-hotkeys.png" width="280" alt="Tab Phím tắt của Photon VNKey"></td>
  </tr>
</table>

## Hướng dẫn sử dụng

Chọn **Photon VNKey** trong Fcitx5 để gõ tiếng Việt. Để chuyển sang tiếng Anh, dùng phím chuyển bộ gõ mặc định của Fcitx5 về **Keyboard – English (US)** (Photon không tạo công tắc Anh/Việt riêng).

### Ví dụ thao tác mặc định

| Thao tác | Phím nhập | Kết quả |
| --- | --- | --- |
| Telex | `Tieengs Vieejt` | Tiếng Việt |
| VNI | `Tie61ng Vie65t` | Tiếng Việt |
| Tự khôi phục từ tiếng Anh | `text world restore` | text world restore |
| Ngắt từ (mặc định `Ctrl trái`) | `tieen` + `Ctrl_L` + `s` | tiêns |
| Khôi phục / đảo EN↔VI (`Esc`) | `aw` + `Esc` | aw *(bấm `Esc` lần nữa về `ă`)* |
| Xóa từ đang soạn (`Ctrl+BackSpace`) | `xin chaof` + `Ctrl+BackSpace` | `xin ` |
| Quay lại sửa từ trước | `xin chao ` + `BackSpace` + `f` | xin chào |

### Các chế độ gõ

- **Tự động** *(khuyên dùng)*: tự chọn `SurroundingText` khi ổn định, dùng `Backspace` (kèm trì hoãn đồng bộ trên `ibus`/`dbus`) cho trình duyệt và Qt6 Wayland, `Terminal` cho terminal VTE, và `Preedit` khi ứng dụng không nhận phím gửi lại.
- **SurroundingText**: cập nhật trực tiếp văn bản quanh con trỏ. Tự chuyển sang `Backspace` nếu gặp canvas editor (như Google Docs) hoặc `Preedit` nếu ô nhập không hỗ trợ.
- **Backspace**: gửi `BackSpace` xóa phần thay đổi rồi gửi phần chữ mới.
- **Preedit**: gạch chân từ đang soạn và chỉ gửi văn bản khi kết thúc từ.

### 3 tab trong Cài đặt

1. **Chung:**
   - Chọn **Kiểu gõ** (`Telex` / `VNI`) và **Chế độ gõ**.
   - Bật/tắt **Gõ tắt**, mở **Bảng gõ tắt** để thêm cặp viết tắt (`Viết tắt` → `Thay bằng`, có tùy chọn phân biệt hoa thường), và mở **Theo ứng dụng** để ép chế độ riêng cho một chương trình cụ thể.
2. **Quy tắc:**
   - *Quy tắc bỏ dấu:* **Bỏ dấu tự do**, **Dấu kiểu mới** (`hoà` thay vì `hòa`), **W → ư** (`Tắt` / `Trừ đầu từ` / `Luôn bật`), **`[ ]` → ơ ư** *(2 mục cuối tự ẩn khi dùng VNI)*.
   - *Xóa &amp; khôi phục:* **Backspace xóa dấu trước**, **Tự khôi phục từ tiếng Anh**, **Giữ chữ Preedit khi bấm chuột**, và **Chế độ Vim** (`Tắt` / `Tự động (Terminal)` / `Luôn bật`).
3. **Phím tắt:**
   - Bấm vào nút phím tắt rồi nhấn phím hoặc tổ hợp phím mới để gán cho: **Ngắt từ**, **Xóa từ đang soạn**, **Khôi phục phím gốc / EN↔VI**, **Bật/tắt gõ tắt nhanh**, **Đổi nhanh Telex ↔ VNI**.
   - Mỗi dòng đều có nút **Tắt phím tắt** và **Về mặc định**. Bấm **Lưu** ở góc trên bên phải để áp dụng.

## Cài đặt nhanh (Fedora, Arch, Debian/Ubuntu)

Chạy bằng tài khoản desktop (không chạy trực tiếp bằng `sudo`). Script tự nhận diện bản phân phối, tải gói `.rpm`, `.pkg.tar.zst` hoặc `.deb` từ [GitHub Releases](https://github.com/tienv2i/photon-vnkey/releases), kiểm tra `SHA256SUMS`, cài đặt và thêm Photon VNKey vào Fcitx5:

```bash
curl -fsSL https://raw.githubusercontent.com/tienv2i/photon-vnkey/main/install.sh | bash
```

Hoặc tải trực tiếp gói cài đặt tại [trang phát hành](https://github.com/tienv2i/photon-vnkey/releases):

- **Fedora / RHEL / openSUSE (`.rpm`):**
  ```bash
  sudo dnf install ./photon-vnkey-*.rpm
  ```
- **Arch Linux / CachyOS / EndeavourOS / Manjaro (`.pkg.tar.zst`):**
  ```bash
  sudo pacman -U ./photon-vnkey-*.pkg.tar.zst
  ```
- **Debian / Ubuntu / Linux Mint / Pop!_OS (`.deb`):**
  ```bash
  sudo apt install ./photon-vnkey_*.deb
  ```

Cấu hình cá nhân được lưu tại `~/.config/fcitx5/conf/photon-vnkey.conf`.

### Gõ trực tiếp trong GNOME Console (KGX) trên Arch Linux

Nếu dùng GNOME Wayland và muốn KGX gõ trực tiếp (không dùng Preedit), đảm bảo đã cài `fcitx5-gtk` và thêm `GTK_IM_MODULE=fcitx` vào `~/.config/environment.d/90-fcitx5.conf`, rồi chạy:

```bash
dbus-update-activation-environment --systemd GTK_IM_MODULE=fcitx
```

Đóng toàn bộ cửa sổ KGX và mở lại từ menu ứng dụng. Xem thêm tại [docs/ai-help.md](docs/ai-help.md).

Trên X11, nếu tab đầu tiên của KGX hiện nguyên `tieengs`, thử mở tab mới bằng `Ctrl+Shift+T`, quay lại tab cũ rồi chọn lại Photon VNKey.

### Chrome và Code - OSS trên Sway

Nếu app hiện nguyên `tieengs`, thoát hẳn app rồi thử chạy với `--ozone-platform=wayland --enable-wayland-ime --wayland-text-input-version=3`. Chọn Photon VNKey trong ô nhập và gõ lại. Xem [cách kiểm tra kết nối Fcitx5](docs/ai-help.md#chrome-và-code---oss-trên-sway).

## Biên dịch từ mã nguồn

Yêu cầu: Fcitx5 5.1+, Rust 1.88+, trình biên dịch C++20, CMake 3.20+, GLib 2, GTK4 + Libadwaita 1.4+.

- **Fedora:**
  ```bash
  sudo dnf install git fcitx5 fcitx5-devel glib2-devel gcc-c++ cmake ninja-build \
    pkgconf-pkg-config rust cargo python3-dbus python3-gobject gtk4 libadwaita dbus-daemon
  ```
- **Arch Linux:**
  ```bash
  sudo pacman -S --needed git fcitx5 glib2 gcc cmake ninja pkgconf \
    rust python-dbus python-gobject gtk4 libadwaita dbus
  ```
- **Debian / Ubuntu:**
  ```bash
  sudo apt install git fcitx5 libfcitx5core-dev libfcitx5config-dev libfcitx5utils-dev \
    libglib2.0-dev g++ cmake ninja-build pkg-config python3-dbus python3-gi \
    gir1.2-gtk-4.0 gir1.2-adw-1 dbus-daemon
  ```
  *(Trên Ubuntu 24.04 / Debian 12, cài Rust 1.88+ qua [rustup](https://rustup.rs/).)*

```bash
git clone https://github.com/tienv2i/photon-vnkey.git
cd photon-vnkey
./install.sh --source
```

Để gỡ bản cài từ mã nguồn, chạy `./dev uninstall` từ thư mục dự án trước khi xóa thư mục (cấu hình cá nhân được giữ lại).

## Phát triển

Các phụ thuộc Rust đã được vendor sẵn trong `bamboo-rs/vendor` (build ngoại tuyến).

| Lệnh | Tác dụng |
| --- | --- |
| `./dev "Tieengs Vieejt"` | Thử Telex với cấu hình mặc định |
| `./dev --vni "Vie65t"` | Thử VNI |
| `./dev test` | Chạy unit test lõi Rust |
| `./dev plugin` | Build và kiểm thử bộ gõ, cấu hình D-Bus trong phiên riêng |
| `./dev install` | Cài bản dev cho tài khoản hiện tại |
| `./dev reload` | Build phần thay đổi, chạy test và nạp lại vào Fcitx5 |
| `./dev restart` | Khởi động lại Fcitx5 với bản đã build |
| `./dev status` | Kiểm tra thư viện đang nạp và nhóm bộ gõ |
| `./dev use` / `./dev back` | Chuyển nhanh Photon VNKey / bàn phím US |

## Nguồn gốc và giấy phép

Photon VNKey phát triển từ [Ngó Sen](https://github.com/ngosen/ngosen) (`0491fe89`) và sử dụng [Bamboo Core](https://github.com/ngosen/bamboo_core) (`c6f9bd7c`). Cảm ơn các tác giả và cộng đồng đóng góp.

Plugin phát hành theo [GPL-3.0-or-later](LICENSE), phần tích hợp Rust theo [LGPL-2.1-or-later](LICENSES/LGPL-2.1-or-later.txt), và `bamboo-core` theo [MIT](LICENSES/MIT.txt). Bạn được tự do sử dụng, chỉnh sửa và phân phối lại mã nguồn với điều kiện giữ nguyên tệp [NOTICE](NOTICE), các thông báo bản quyền và ghi rõ nguồn tham khảo tới **Photon VNKey** cùng các dự án thượng nguồn (theo mục 5 &amp; 7(b) của GPL-3.0).
