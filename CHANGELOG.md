## 1.0.0-beta

Bản thử nghiệm đầu tiên của Photon VNKey dành cho Fcitx5 trên Linux, đã kiểm thử trên Fedora 45 với GNOME Wayland.

- Gõ Unicode bằng Telex hoặc VNI. Fcitx5 quản lý việc chuyển bàn phím.
- Gõ trực tiếp hoặc gạch chân theo ứng dụng. Giữ chế độ soạn tạm khi ứng dụng không cung cấp văn bản quanh con trỏ, kể cả Codex chạy trong Ptyxis.
- Gõ tắt do người dùng định nghĩa, có tùy chọn phân biệt chữ hoa và chữ thường.
- Cài đặt GTK gọn nhẹ và menu **pv** trên desktop.
- Không tự sửa, dự đoán hay học từ.

### Cài đặt

Tải `photon-vnkey-1.0.0-beta.tar.gz` và `SHA256SUMS` vào cùng thư mục. Sau khi cài [các gói cần thiết](https://github.com/tienv2i/photon-vnkey/blob/v1.0.0-beta/README.md#cài-đặt-trên-fedora), chạy trong phiên Fcitx5 đang hoạt động.

```bash
sha256sum -c SHA256SUMS
tar -xzf photon-vnkey-1.0.0-beta.tar.gz
cd photon-vnkey-1.0.0-beta
./install.sh
```

Bản phát hành gồm mã nguồn và thư viện Rust đi kèm. Trình cài đặt biên dịch trên máy và tạo liên kết trong tài khoản hiện tại. Hãy giữ thư mục dự án sau khi cài. Chạy `./dev uninstall` trước khi xóa hoặc chuyển thư mục.
