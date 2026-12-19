<p align="center">
  <img src="data/icons/hicolor/scalable/apps/local.photon.VNKey.Settings.svg" width="80" alt="Biểu tượng pv">
</p>

# Photon VNKey

Bộ gõ tiếng Việt Unicode cho **Fcitx5** trên Linux. Chọn Telex hoặc VNI, gõ theo quy tắc của bạn. Photon không tự sửa chính tả, đoán dấu, học từ hay mở rộng chữ viết tắt có sẵn.

[**Tải 1.0.0-beta**](https://github.com/tienv2i/photon-vnkey/releases/tag/v1.0.0-beta) · [Thay đổi](CHANGELOG.md) · [Báo lỗi](https://github.com/tienv2i/photon-vnkey/issues)

## Sử dụng

Chọn **Photon VNKey** trong Fcitx5 để gõ tiếng Việt. Để gõ tiếng Anh, chuyển sang **Keyboard – English (US)** bằng phím chuyển bộ gõ của Fcitx5. Photon không có công tắc Anh/Việt riêng.

| Kiểu gõ | Phím nhập | Kết quả |
| --- | --- | --- |
| Telex | `Tieengs Vieejt` | Tiếng Việt |
| VNI | `Tie61ng Vie65t` | Tiếng Việt |
| Telex mặc định | `ko dc coongty` | ko dc côngty |

Bấm biểu tượng **pv** để đổi kiểu gõ, bật gõ tắt hoặc mở cài đặt. Có thể mở cửa sổ này từ menu ứng dụng hoặc chạy `fcitx5-photon-vnkey-settings`.

<img src="docs/settings.png" width="420" alt="Cửa sổ Photon VNKey với kiểu gõ Telex, chế độ Trực tiếp và tùy chọn gõ tắt">

- **Backspace** (mặc định) gửi chữ ngay, xóa phần cần thay rồi gõ lại phần đó. Trên Ptyxis, Photon dùng mã xóa của terminal. Nếu ứng dụng không nhận phím gửi lại, Photon dùng văn bản quanh con trỏ hoặc soạn tạm.
- **SurroundingText** thay chữ bằng cách cập nhật văn bản quanh con trỏ. Nếu ô nhập không cung cấp văn bản, Photon chuyển sang soạn tạm.
- **Preedit** gạch chân từ đang soạn và gửi khi kết thúc từ.
- **Theo ứng dụng** cho phép chọn một trong ba chế độ riêng cho từng chương trình. Tên lệnh như `/status` trong terminal được gửi trực tiếp trước Enter.
- **Quy tắc gõ** cho phép thay đổi vị trí đặt dấu, cách xử lý W, ngoặc vuông, Backspace và Esc.
- **Bảng gõ tắt** cho phép tự đặt từ viết tắt, ví dụ `ko` → `không`. Bấm **+**, quay lại, bật **Gõ tắt** rồi bấm **Lưu**.

## Cài đặt trên Fedora

Bản beta đã được kiểm thử trên Fedora 45 x86_64, GNOME Wayland và Fcitx5 5.1.25. Cần Fcitx5 đang chạy trong phiên desktop, Rust 1.88 trở lên, trình biên dịch C++20 và libadwaita 1.4 trở lên.

```bash
sudo dnf install git fcitx5 fcitx5-devel glib2-devel gcc-c++ cmake ninja-build \
  pkgconf-pkg-config rust cargo python3-dbus python3-gobject gtk4 libadwaita dbus-daemon
```

Tải [mã nguồn bản beta](https://github.com/tienv2i/photon-vnkey/releases/tag/v1.0.0-beta) và giải nén, hoặc dùng Git.

```bash
git clone --branch v1.0.0-beta --depth 1 https://github.com/tienv2i/photon-vnkey.git
cd photon-vnkey
./install.sh
```

Chạy trình cài đặt bằng tài khoản desktop, không dùng sudo. Trình cài biên dịch tại chỗ, chạy kiểm thử, tạo symlink trong `~/.local`, khởi động lại Fcitx5 và thêm Photon vào nhóm hiện tại. Hãy hoàn tất từ đang gõ trước khi chạy và giữ thư mục dự án sau khi cài.

Cấu hình mặc định nằm ở `~/.config/fcitx5/conf/photon-vnkey.conf`. Để gỡ, chạy `./dev uninstall` từ thư mục dự án trước khi di chuyển hoặc xóa thư mục. Cấu hình cá nhân được giữ lại.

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

Nếu gặp lỗi, vui lòng [mở issue](https://github.com/tienv2i/photon-vnkey/issues) kèm ứng dụng, phiên bản Fcitx5, kiểu gõ, phím đã nhập và kết quả mong đợi. Chỉ dùng ví dụ không chứa thông tin riêng tư.

## Nguồn gốc và giấy phép

Photon VNKey phát triển từ [Ngó Sen](https://github.com/ngosen/ngosen/tree/0491fe89295bfa944f716b68cb8cb03888e149d7) và sử dụng [Bamboo Core](https://github.com/ngosen/bamboo_core/tree/c6f9bd7c0186f938a67e7a3263befe1f18cae8bf). Cảm ơn các tác giả và cộng đồng đóng góp.

Plugin dùng [GPL-3.0-or-later](LICENSE), phần tích hợp Rust dùng [LGPL-2.1-or-later](LICENSES/LGPL-2.1-or-later.txt). Các phụ thuộc đi kèm giữ giấy phép riêng.
