<p align="center">
  <img src="data/icons/hicolor/scalable/apps/local.photon.VNKey.Settings.svg" width="80" alt="Biểu tượng pv">
</p>

# Photon VNKey

Bộ gõ tiếng Việt Unicode cho **Fcitx5** trên Linux. Chọn Telex hoặc VNI, gõ theo quy tắc của bạn. Photon không tự sửa chính tả, đoán dấu, học từ hay mở rộng chữ viết tắt có sẵn.

[**Tải 1.4.0**](https://github.com/tienv2i/photon-vnkey/releases/tag/v1.4.0) · [Thay đổi](CHANGELOG.md) · [Báo lỗi](https://github.com/tienv2i/photon-vnkey/issues)

## Sử dụng

Chọn **Photon VNKey** trong Fcitx5 để gõ tiếng Việt. Để gõ tiếng Anh, chuyển sang **Keyboard – English (US)** bằng phím chuyển bộ gõ của Fcitx5. Photon không có công tắc Anh/Việt riêng.

| Kiểu gõ | Phím nhập | Kết quả |
| --- | --- | --- |
| Telex | `Tieengs Vieejt` | Tiếng Việt |
| VNI | `Tie61ng Vie65t` | Tiếng Việt |
| Telex mặc định | `ko dc coongty` | ko dc côngty |
| Ngắt từ | `tieen` + `Ctrl_L` + `s` | tiêns |

Bấm biểu tượng **pv** để đổi kiểu gõ, bật gõ tắt hoặc mở cài đặt. Có thể mở cửa sổ này từ menu ứng dụng hoặc chạy `fcitx5-photon-vnkey-settings`.

<img src="docs/settings.png" width="420" alt="Cửa sổ Photon VNKey với kiểu gõ Telex, chế độ Trực tiếp và tùy chọn gõ tắt">

- **Tự động** (mặc định) tự chọn chế độ phù hợp theo từng ứng dụng (`SurroundingText`, `Backspace`, `Terminal` hoặc `Preedit`), kèm trì hoãn commit sau `BackSpace` trên GNOME Wayland (`ibus` / `dbus`), tự xử lý autocomplete trên thanh địa chỉ trình duyệt và các trình soạn thảo web (Google Docs, Facebook, Pinterest, Gemini).
- **SurroundingText** thay chữ bằng cách cập nhật văn bản quanh con trỏ. Nếu ô nhập không cung cấp văn bản (hoặc là canvas editor như Google Docs), Photon tự chuyển sang `Backspace` hoặc soạn tạm.
- **Backspace** gửi chữ ngay, xóa phần cần thay rồi gõ lại phần đó. Trên Ptyxis/VTE, Photon dùng mã xóa của terminal.
- **Preedit** gạch chân từ đang soạn và gửi khi kết thúc từ.
- **Xóa lùi nhiều từ (Line History):** bấm `BackSpace` qua khoảng trắng/dấu câu để quay lại bỏ dấu, đổi dấu hoặc khôi phục phím gốc cho các từ trước đó trên cùng dòng.
- **Cài đặt 3 tab (`Chung` · `Tùy chọn gõ` · `Phím tắt`):**
  - **Chung:** chọn `Telex` / `VNI`, chế độ gõ, bật/tắt **Gõ tắt**, quản lý **Bảng gõ tắt** (ví dụ `ko` → `không`) và **Theo ứng dụng**.
  - **Tùy chọn gõ:** tùy chỉnh *Quy tắc bỏ dấu* (bỏ dấu tự do, dấu kiểu mới, `W → ư`, `[ ] → ơ ư`) và *Xóa & khôi phục* (Backspace xóa dấu trước, tự khôi phục từ tiếng Anh, giữ chữ Preedit khi bấm chuột, **Chế độ Vim** tự nhận `vim`/`nvim` trong terminal).
  - **Phím tắt:** bấm trực tiếp để gán (kèm nút Tắt / Về mặc định) cho 5 thao tác: **Ngắt từ** (mặc định `Ctrl trái`), **Xóa từ đang soạn** (`Ctrl+BackSpace`), **Khôi phục phím gốc / EN↔VI** (`Esc`), **Bật/tắt gõ tắt nhanh**, và **Đổi nhanh Telex ↔ VNI**.
- Tên lệnh như `/status` trong terminal được gửi trực tiếp trước `Enter`.

## Cài đặt nhanh (Fedora, Arch, Debian/Ubuntu)

Chạy bằng tài khoản desktop (không chạy trực tiếp bằng `sudo`). Script tự nhận diện bản phân phối Linux, tải gói `.rpm`, `.pkg.tar.zst` hoặc `.deb` từ [GitHub Releases](https://github.com/tienv2i/photon-vnkey/releases), kiểm tra `SHA256SUMS`, cài đặt và thêm Photon VNKey vào Fcitx5:

```bash
curl -fsSL https://raw.githubusercontent.com/tienv2i/photon-vnkey/main/install.sh | bash
```

Hoặc tải trực tiếp gói cài đặt tại [trang phát hành v1.4.0](https://github.com/tienv2i/photon-vnkey/releases/tag/v1.4.0):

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

Cấu hình cá nhân nằm ở `~/.config/fcitx5/conf/photon-vnkey.conf`.

### Gõ trực tiếp trong GNOME Console (KGX) trên Arch Linux

Nếu dùng GNOME Wayland và chế độ **Backspace** bị lặp chữ (gõ `tieengs` ra `tieêngếng`) hoặc chuyển sang soạn tạm, bạn có thể cho GTK kết nối trực tiếp với Fcitx5. Cách này dùng được cả với bản Photon VNKey cũ và áp dụng cho các app GTK của tài khoản hiện tại.

Kiểm tra máy đã cài gói `fcitx5-gtk`. Tạo thư mục bằng `mkdir -p ~/.config/environment.d`, rồi thêm hoặc sửa dòng sau trong `~/.config/environment.d/90-fcitx5.conf`:

```ini
GTK_IM_MODULE=fcitx
```

Để áp dụng ngay mà không cần đăng xuất, chạy:

```bash
dbus-update-activation-environment --systemd GTK_IM_MODULE=fcitx
```

Đóng tất cả cửa sổ KGX rồi mở lại từ menu ứng dụng. Chọn Telex và Backspace, gõ `tieengs vieetj` rồi nhấn Space. Kết quả đúng là `tiếng việt`.

## Biên dịch từ mã nguồn

Cần Fcitx5 5.1+, Rust 1.88+, trình biên dịch C++20, CMake 3.20+, GLib 2 và GTK4 + Libadwaita 1.4+.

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
  *(Trên Ubuntu 24.04/Debian 12, cài Rust 1.88+ qua [rustup](https://rustup.rs/).)*

```bash
git clone --branch v1.4.0 --depth 1 https://github.com/tienv2i/photon-vnkey.git
cd photon-vnkey
./install.sh --source
```

Để gỡ bản cài từ mã nguồn, chạy `./dev uninstall` từ thư mục dự án trước khi xóa thư mục. Cấu hình cá nhân được giữ lại.

## Phát triển

Các phụ thuộc Rust đã có trong `bamboo-rs/vendor`. Các lệnh Cargo của dự án chạy ngoại tuyến.

| Lệnh | Tác dụng |
| --- | --- |
| `./dev "Tieengs Vieejt"` | Thử Telex với cấu hình mặc định |
| `./dev --vni "Vie65t"` | Thử VNI |
| `./dev test` | Kiểm thử lõi Rust |
| `./dev plugin` | Build và kiểm thử bộ gõ, menu, lưu cấu hình trong phiên riêng |
| `./dev install` | Cài bản dev cho tài khoản hiện tại |
| `./dev reload` | Build phần thay đổi, kiểm thử và khởi động lại Fcitx5 |
| `./dev restart` | Nạp lại bản đã build |
| `./dev status` | Xem thư viện đang nạp và nhóm bộ gõ |
| `./dev use` / `./dev back` | Chọn Photon VNKey / bàn phím US |

Nếu gặp lỗi, vui lòng [mở issue](https://github.com/tienv2i/photon-vnkey/issues) kèm bản phân phối Linux, ứng dụng, phiên bản Fcitx5, kiểu gõ, phím đã nhập và kết quả mong đợi.

## Nguồn gốc và giấy phép

Photon VNKey phát triển từ [Ngó Sen](https://github.com/ngosen/ngosen) (`0491fe89`) và sử dụng [Bamboo Core](https://github.com/ngosen/bamboo_core) (`c6f9bd7c`). Cảm ơn các tác giả và cộng đồng đóng góp.

Plugin phát hành theo [GPL-3.0-or-later](LICENSE), phần tích hợp Rust theo [LGPL-2.1-or-later](LICENSES/LGPL-2.1-or-later.txt), và `bamboo-core` theo [MIT](LICENSES/MIT.txt). Bạn được tự do sử dụng, chỉnh sửa và phân phối lại mã nguồn với điều kiện giữ nguyên tệp [NOTICE](NOTICE), các thông báo bản quyền và ghi rõ nguồn tham khảo tới **Photon VNKey** cùng các dự án thượng nguồn (theo mục 5 & 7(b) của GPL-3.0).
