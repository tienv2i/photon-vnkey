<p align="center">
  <img src="data/icons/hicolor/scalable/apps/local.photon.VNKey.Settings.svg" width="80" alt="Biểu tượng Photon VNKey">
</p>

<h1 align="center">Photon VNKey</h1>

<p align="center">
  Bộ gõ tiếng Việt Unicode gọn nhẹ cho <strong>Fcitx5 và IBus</strong> trên Linux (Wayland &amp; X11).<br>
  Gõ Telex hoặc VNI trên Linux.
</p>

<p align="center">
  <a href="https://github.com/tienv2i/photon-vnkey/releases">Tải bản phát hành</a> ·
  <a href="CHANGELOG.md">Thay đổi</a> ·
  <a href="NOTICE">Bản quyền &amp; Ghi nhận</a> ·
  <a href="https://github.com/tienv2i/photon-vnkey/issues">Báo lỗi</a>
</p>

---

## Chọn bộ gõ

| Phiên đang dùng | Gói | Lệnh mở thiết lập |
| --- | --- | --- |
| Fcitx5 | `photon-vnkey` | `fcitx5-photon-vnkey-settings` |
| IBus, kể cả GNOME dùng IBus | `photon-vnkey-ibus` | `ibus-photon-vnkey-settings` |

[Cài đặt và quản lý](#cài-đặt-nhanh-fedora-arch-debianubuntu) · [Thiết lập sau khi cài package](#thiết-lập-sau-khi-cài-package)

### IBus

Bản IBus dùng trực tiếp `ibus-daemon`. Có thể cài riêng trên máy không có Fcitx5. Mặc định, từ đang gõ nằm trong **Preedit**. Gõ `tieengs vieejt` bằng Telex hoặc `tie61ng vie65t` bằng VNI để thử. Dùng `Esc` để chuyển qua lại giữa phím gốc và chữ đã ghép, `Backspace` để sửa và `Ctrl+Backspace` để xóa từ đang soạn.

Trong **Chung**, chọn kiểu gõ, chế độ gõ và cách xóa hoặc khôi phục chữ. **Quy tắc** chứa các tùy chọn đặt dấu, phím W và ngoặc vuông. Bản IBus cũng có **Phím tắt** và **Gõ tắt**. Chế độ Vim và mục **Ứng dụng** chỉ có trên Fcitx5.

## Tính năng Fcitx5

- **Gõ trực tiếp (Telex &amp; VNI):** chế độ **Tự động** tự chọn chiến lược phù hợp theo từng ứng dụng (`SurroundingText`, `Backspace`, `Terminal` hoặc `Preedit`) mà không cần cấu hình biến môi trường `GTK_IM_MODULE` / `QT_IM_MODULE`.
- **Tương thích tốt trên GNOME Wayland &amp; ứng dụng thực tế:**
  - Trì hoãn `commitString` sau `BackSpace` trên cầu `ibus` / `dbus` giúp **Telegram (Qt6 Wayland)**, **Google Docs**, **Firefox**, **Brave/Chromium**, **Facebook**, **Pinterest** và **Gemini** gõ tiếng Việt ổn định, không mất dấu hay dính chữ khi gõ nhanh + `Enter`.
  - Xử lý inline autocomplete trên **thanh địa chỉ (Omnibox)**: không bị lặp nguyên âm (`tieê`/`toôi`), và phím `BackSpace` đầu tiên chỉ xóa phần gợi ý mà giữ nguyên URL bạn vừa gõ.
  - Hỗ trợ terminal (`Konsole`, `KGX`, `Ptyxis`, `Alacritty`, `kitty`, `xterm`) và gửi thẳng lệnh gạch chéo (`/status`) trước `Enter`. Khi nhận diện được terminal, Photon giữ nguyên phím gõ tắt nếu nội dung thay thế có nhiều dòng để tránh chạy lệnh ngoài ý muốn.
- **Xóa lùi sửa từ trước (Line History):** bấm `BackSpace` qua khoảng trắng hoặc dấu câu để quay lại bỏ dấu, đổi dấu hoặc bấm `Esc` khôi phục phím gốc cho các từ trước đó trên cùng một dòng.
- **Chế độ Vim:** tự nhận diện `vi` / `vim` / `nvim` / `view` / `vimdiff` trong terminal (hoặc bật toàn cục cho VS Code Vim, Zed, Neovide...). Tự nhường phím lệnh ở Normal/Visual/Command-line (`dd`, `ee`, `ciw`, `:wq`) và thoát Insert mode trong 1 lần bấm `Esc` mà không phá chữ tiếng Việt.
- **Tùy chỉnh 5 phím tắt trực tiếp:** bấm để gán phím đơn (kể cả `Ctrl trái`, `Shift phải`, `Alt phải`) hoặc tổ hợp phím, kèm nút tắt và đặt lại mặc định.
- **Gõ tắt &amp; Theo ứng dụng:** tự định nghĩa bảng viết tắt (ví dụ `ko` → `không`) và chọn chế độ gõ riêng cho từng ứng dụng khi cần.

## Giao diện cài đặt Fcitx5

Mở bằng biểu tượng **pv** trên thanh trạng thái Fcitx5, từ menu ứng dụng, hoặc chạy `fcitx5-photon-vnkey-settings`:

<table>
  <tr>
    <td align="center"><strong>Mục Chung</strong></td>
    <td align="center"><strong>Mục Quy tắc</strong></td>
    <td align="center"><strong>Mục Phím tắt</strong></td>
  </tr>
  <tr>
    <td><img src="docs/settings.png" width="280" alt="Mục Chung của Photon VNKey"></td>
    <td><img src="docs/settings-typing.png" width="280" alt="Mục Quy tắc của Photon VNKey"></td>
    <td><img src="docs/settings-hotkeys.png" width="280" alt="Mục Phím tắt của Photon VNKey"></td>
  </tr>
</table>

## Hướng dẫn sử dụng Fcitx5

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

- **Tự động** *(khuyên dùng)*: tự chọn `SurroundingText` khi ổn định, dùng `Backspace` cho Konsole, `Terminal` cho terminal nhận DEL và `Preedit` khi ứng dụng không nhận phím gửi lại. Với Fcitx5, sau khi gửi `Backspace` qua Wayland, D-Bus hoặc IBus, Photon chờ app báo đã xóa chữ hoặc hết thời gian chờ rồi mới commit chữ thay thế.
- **SurroundingText**: cập nhật trực tiếp văn bản quanh con trỏ. Tự chuyển sang `Backspace` nếu gặp canvas editor (như Google Docs) hoặc `Preedit` nếu ô nhập không hỗ trợ.
- **Backspace**: gửi `BackSpace` xóa phần thay đổi rồi gửi phần chữ mới.
- **Preedit**: gạch chân từ đang soạn và chỉ gửi văn bản khi kết thúc từ.

### Gõ trực tiếp theo ứng dụng

- **Wine và WordCraft qua XIM** dùng XTEST trên X11. Trên XWayland, Photon gửi Backspace đến cửa sổ đang có focus. Với Wine, Photon tách các lần xóa để game có thời gian nhận từng phím.
- **WPS qua frontend IBus của Fcitx5** nhận Backspace qua cửa sổ X11. Nếu không xác nhận được cửa sổ đích, Photon dùng preedit cho cả ba app.
- **Terminal xterm.js** trong VS Code và một số trình duyệt có thể liên tục trả về surrounding text rỗng. Ở chế độ Tự động, Photon chuyển các từ sau sang preedit khi phát hiện dấu hiệu này. Khi ô nhập báo lại nội dung, Photon chọn lại cách gõ cho từ tiếp theo.
- **Độ trễ sau Backspace** tự điều chỉnh theo phản hồi của từng ô nhập. Nếu xác nhận được chữ cũ đã bị xóa, Photon gửi chữ thay thế ở lượt event kế tiếp. Với ô không cung cấp nội dung để đối chiếu, Photon dùng thời gian chờ mặc định.

### Các mục trong thanh bên trái

- **Chung** cho phép chọn Telex hoặc VNI, chế độ gõ, chế độ Vim và cách xóa hoặc khôi phục chữ.
- **Quy tắc** gồm bỏ dấu tự do, dấu kiểu mới, phím W và ngoặc vuông. Hai tùy chọn cuối tự ẩn khi dùng VNI.
- **Phím tắt** cho phép gán tổ hợp phím mới, tắt hoặc khôi phục từng phím về mặc định.
- **Gõ tắt** có công tắc bật gõ tắt, tùy chọn phân biệt hoa thường và bảng thay thế. Ví dụ, nhập `ko` và `không` rồi bấm **Thêm**.
- **Ứng dụng** cho phép chọn chế độ gõ riêng theo tên chương trình, ví dụ `org.kde.konsole`.

Bấm **Lưu** ở góc dưới bên phải để áp dụng hoặc **Hủy** để bỏ thay đổi. **Mặc định** đặt lại các tùy chọn và phím tắt, giữ nguyên bảng gõ tắt và danh sách ứng dụng.

## Cài đặt nhanh (Fedora, Arch, Debian/Ubuntu)

Dùng tài khoản desktop. Script chỉ gọi `sudo` cho trình quản lý gói. Tải và xem script trước khi chạy.

```bash
curl -fL https://raw.githubusercontent.com/tienv2i/photon-vnkey/main/install.sh -o install.sh
bash install.sh
```

Menu cho chọn backend rồi chọn thao tác. Khi chạy tự động, ghi rõ backend. Nếu bỏ qua `--backend`, script chọn Fcitx5 để giữ tương thích với lệnh cũ. Thay `ibus` bằng `fcitx5` trong các lệnh sau để quản lý Fcitx5.

```bash
bash install.sh install --backend ibus
bash install.sh update --backend ibus
bash install.sh status --backend ibus
bash install.sh reset --backend ibus
bash install.sh uninstall --backend ibus
```

- Cài và cập nhật dùng gói phù hợp trong [GitHub Releases](https://github.com/tienv2i/photon-vnkey/releases) và kiểm tra `SHA256SUMS`. Dùng `--version vX.Y.Z` để chọn tag. Khi bản phát hành chưa có gói IBus cho máy bạn, dùng [mã nguồn](#biên-dịch-từ-mã-nguồn).
- `reset` đặt lại cấu hình của backend đã chọn, kể cả gõ tắt và quy tắc theo app của Fcitx5. Bản sao lưu nằm trong `$XDG_STATE_HOME/photon-vnkey/backups` hoặc `~/.local/state/photon-vnkey/backups`. Script in đường dẫn sau khi đặt lại.
- `uninstall` gỡ gói Photon đã chọn, giữ cấu hình cá nhân và bộ khung IBus hoặc Fcitx5. Chuyển sang bàn phím khác trước khi gỡ. Cả `reset` và `uninstall` yêu cầu xác nhận. Chỉ thêm `--yes` nếu muốn bỏ qua bước này.
- Nếu trước đó cài bằng `./dev install`, dùng `./install.sh uninstall --backend fcitx5 --source` từ chính repo đó để gỡ liên kết trước khi chuyển sang gói hệ thống.

### Thiết lập sau khi cài package

**IBus** — Trong phiên dùng IBus, vào phần bàn phím của GNOME, thêm nguồn nhập **Vietnamese → Photon VNKey**. Trên desktop khác, mở `ibus-setup` và thêm Photon VNKey trong tab Input Method. Nếu chưa thấy, đăng xuất rồi đăng nhập lại. Dùng `ibus list-engine | grep photon-vnkey` để kiểm tra và `ibus engine photon-vnkey` để chọn thử trong phiên IBus đang chạy. Cấu hình lưu riêng trong GSettings với schema `local.photon.VNKey.IBus`.

**Fcitx5** — Mở `fcitx5-configtool` và thêm Photon VNKey vào nhóm đang dùng nếu script chưa thêm. Cấu hình mặc định nằm tại `~/.config/fcitx5/conf/photon-vnkey.conf`.

Có thể cài hai gói cùng lúc. Chỉ chạy một framework quản lý bàn phím trong mỗi phiên desktop. Script không tự đổi framework của hệ thống.

#### Chuyển từ Fcitx5 sang IBus trên GNOME Wayland

Nếu trước đó dùng Fcitx5 (đặc biệt khi từng đặt `GTK_IM_MODULE=fcitx`), tắt autostart của Fcitx5, gỡ biến môi trường `GTK_IM_MODULE` rồi bật lại nguồn nhập IBus:

```bash
# 1. Tắt Fcitx5 và chặn tự khởi động
mkdir -p ~/.config/autostart
printf '[Desktop Entry]\nType=Application\nName=Fcitx 5\nHidden=true\n' > ~/.config/autostart/org.fcitx.Fcitx5.desktop
fcitx5-remote -e 2>/dev/null || true

# 2. Gỡ GTK_IM_MODULE=fcitx và tải lại môi trường phiên người dùng
rm -f ~/.config/environment.d/90-fcitx5.conf
systemctl --user daemon-reload
systemctl --user unset-environment GTK_IM_MODULE

# 3. Thêm Photon VNKey vào nguồn nhập GNOME và khởi chạy IBus
gsettings set org.gnome.desktop.input-sources sources "[('xkb', 'us'), ('ibus', 'photon-vnkey')]"
env -u GTK_IM_MODULE ibus-daemon --panel disable --xim -r -d
ibus engine photon-vnkey
```

Mở lại các ứng dụng đang chạy (hoặc đăng xuất rồi đăng nhập lại) để toàn bộ phiên bỏ hẳn `GTK_IM_MODULE=fcitx`.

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

### IBus

Cần IBus 1.5.26 trở lên, CMake 3.20+, C++17, Rust 1.88+, GLib, D-Bus và công cụ đóng gói. Cài các gói phát triển tương ứng trước khi build.

```bash
# Arch
sudo pacman -S --needed git base-devel cmake rust ibus glib2 dbus python-gobject python-dbus gtk4 libadwaita
# Debian hoặc Ubuntu
sudo apt install git build-essential cmake pkg-config ibus libibus-1.0-dev libglib2.0-dev dbus-daemon dpkg-dev
# Fedora
sudo dnf install git cmake gcc-c++ pkgconf-pkg-config ibus ibus-devel glib2-devel dbus-daemon rpm-build rust cargo
```

Nếu Rust trên distro quá cũ, dùng [rustup](https://rustup.rs/). Script build và chạy test với `ibus-daemon` riêng trước khi cài gói.

```bash
git clone https://github.com/tienv2i/photon-vnkey.git
cd photon-vnkey
./install.sh install --backend ibus --source
```

Để cập nhật từ mã nguồn, chạy `git pull --ff-only` rồi `./install.sh update --backend ibus --source`. Để chỉ build và test, chạy các lệnh sau.

```bash
cmake -S . -B build -DPHOTON_FCITX5=OFF -DPHOTON_IBUS=ON -DCMAKE_INSTALL_PREFIX=/usr
cmake --build build
ctest --test-dir build --output-on-failure
```

### Fcitx5

Yêu cầu: Fcitx5 5.1+, Rust 1.88+, trình biên dịch C++20, CMake 3.20+, GLib 2, GTK4 + Libadwaita 1.4+. Cài thêm các gói phát triển cung cấp `xcb`, `xcb-keysyms` và `xcb-xtest` trước khi chạy CMake để bật xử lý X11 cho Wine, WordCraft và WPS. Có thể tắt phần này bằng `-DPHOTON_X11=OFF`.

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
