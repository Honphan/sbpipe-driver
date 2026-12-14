# sbpipe — character device

Character Driver `sbpipe` được phát triển từ driver `simplebuf` thành một character device kiểu
pipe: nhiều tiến trình cùng đọc/ghi đồng thời mà không byte nào bị mất, bị đọc
hai lần hoặc bị trộn lẫn.

## Cấu trúc project

```
sbpipe/
├── Makefile                 build driver + chương trình test vào build/
├── run_tests.sh             Một script chạy toàn bộ test
├── driver/                  kernel module sbpipe.ko
│   ├── Kbuild               danh sách object
│   ├── sbpipe.h             struct sbpipe_dev, hằng số, khai báo dùng chung
│   ├── ringbuf.h, ringbuf.c ring buffer byte dùng lại được 
│   ├── sbpipe_sync.h        lock + trình tự ngủ/đánh thức 
│   ├── sbpipe_fops.c        open/release/read/write/poll - hành vi của pipe
│   ├── sbpipe_dev.c         vòng đời một thiết bị: buffer, lock, wait queue, cdev, /dev node
│   └── sbpipe_main.c        tham số capacity, vùng số thiết bị, class, init/exit
├── tests/
│   ├── lib/                 thư viện test dùng chung
│   │   ├── testlib.h/.c     CHECK/INFO, thời gian, mở/xả thiết bị, trạng thái luồng
│   │   └── blockop.h/.c     chạy lời gọi chặn trong luồng riêng, kiểm tra "đang ngủ"
│   ├── sbtest/              test chức năng 
│   │   ├── main.c           bảng test case 
│   │   ├── tests.h          khai báo các test
│   │   ├── t_readwrite.c    T01 T03 T04 T07  
│   │   ├── t_blocking.c     T02 T05 T06       
│   │   ├── t_errors.c       T08 T09           
│   │   ├── t_poll.c         T10               
│   │   ├── t_device.c       T12 T13 T14       
│   │   └── t_locking.c      T15             
│   └── stress/              stress test tự kiểm chứng
│       ├── record.h/.c      bản ghi 64 byte: magic, writer, seq, payload, FNV-1a
│       ├── seqmap.h/.c      đánh dấu (writer, seq) đã nhận, dùng chung giữa tiến trình
│       ├── workers.c        writer / reader
│       ├── stress.h         cấu hình + bộ đếm dùng chung
│       └── main.c           tham số, khởi động worker, watchdog, tổng kết
├── scripts/
│   ├── lib/common.sh        log, dấu mốc dmesg, mẫu lỗi kernel
│   ├── lib/module.sh        nạp/gỡ module
│   ├── lib/runner.sh        run_case / run_fn / quét dmesg / bảng tổng kết
│   ├── cases.sh             test viết bằng shell
│   └── experiments/         thí nghiệm lỗi 
├── qemu/                    initramfs, chạy QEMU , cấu hình kernel debug
└── logs/                    log test + dmesg
```

Ba module được build từ **cùng một mã nguồn** trong `driver/`, chỉ khác giá trị
`SBPIPE_BUG` :

| Module | `SBPIPE_BUG` | Ý nghĩa |
|---|---|---|
| `build/sbpipe.ko` | 0 | driver đúng |
| `build/sbpipe_nolock.ko` | 1 | lỗi cố ý: bỏ lock |
| `build/sbpipe_sleeplock.ko` | 2 | lỗi cố ý: ngủ khi giữ lock mà phía đánh thức cần |


## 1. Biên dịch trên máy ảo Ubuntu (x86-64)

```bash
sudo apt install build-essential linux-headers-$(uname -r)
make            # build/sbpipe.ko + build/sbtest + build/stress
make buggy      # build/sbpipe_nolock.ko, build/sbpipe_sleeplock.ko
make module W=1 # kiểm tra thêm cảnh báo mức W=1
make clean      # xoá build/
```

Máy ảo phải có **ít nhất 2 CPU**: test `E00` sẽ không đạt nếu chỉ có 1 CPU.

## 2. Nạp và dùng thử module

```bash
sudo insmod build/sbpipe.ko           # hoặc: sudo insmod build/sbpipe.ko capacity=8192
ls -l /dev/sbpipe*                    # crw-rw-rw- ... /dev/sbpipe0, /dev/sbpipe1
cat /sys/module/sbpipe/parameters/capacity
cat /dev/sbpipe0 &                    # reader ngủ chờ dữ liệu
echo hello > /dev/sbpipe0             # reader in "hello", nhận EOF khi echo đóng
sudo rmmod sbpipe
```

## 3. Chạy bộ test

```bash
sudo ./run_tests.sh                   # chạy toàn bộ test
sudo ./run_tests.sh -s 120            # stress dài hơn
sudo ./run_tests.sh -o "T01 T08 ST1"  # chỉ chạy một số test
./build/sbtest list                   # liệt kê test case chức năng
```

Log được ghi vào `logs/test-<module>-<time>.log` và dmesg của lần chạy vào
`logs/dmesg-<module>-<time>.log`. Mỗi test chạy với module vừa nạp lại,
có giới hạn thời gian.
### Chứng minh bộ test phát hiện lỗi thật

```bash
make buggy
sudo ./run_tests.sh -k build/sbpipe_nolock.ko      # bỏ lock 
sudo ./run_tests.sh -k build/sbpipe_sleeplock.ko   # ngủ khi giữ lock -> treo
```

Cả hai lệnh trên **phải** trả về mã thoát khác 0.

## 4. Chạy trên QEMU ARM64 virt (kernel debug)

```bash
sudo apt install gcc-aarch64-linux-gnu qemu-system-arm flex bison bc libssl-dev libelf-dev
git clone --depth 1 --branch v7.0 https://github.com/torvalds/linux
cd linux
export ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu-
make defconfig
./scripts/kconfig/merge_config.sh -m .config ../sbpipe/qemu/kernel-debug-arm64.config
make olddefconfig && make -j$(nproc) Image modules
cd ../sbpipe
make KDIR=../linux ARCH=arm64 CROSS_COMPILE=aarch64-linux-gnu- module buggy
make -B tests CC=aarch64-linux-gnu-gcc TEST_LDFLAGS="-pthread -static"
# busybox tĩnh cho arm64
qemu/mkinitramfs.sh /path/to/busybox-arm64 initramfs-arm64.cpio.gz
qemu/run-qemu.sh arm64 ../linux/arch/arm64/boot/Image initramfs-arm64.cpio.gz ./run_tests.sh
```

`qemu/run-qemu.sh` chia sẻ thư mục dự án vào máy ảo qua 9p (`/mnt/sbpipe`). Kernel debug bật `PROVE_LOCKING`,
`DEBUG_ATOMIC_SLEEP`, `DEBUG_MUTEXES`, `DETECT_HUNG_TASK`, `DEBUG_KMEMLEAK`,
`DEBUG_LIST`.

## 5. Bảng test case

| Mã | Yêu cầu | Nội dung |
|---|---|---|
| E00 | Nền tảng | máy có ≥ 2 CPU |
| T01 | R1 | read có dữ liệu: ≤ số byte yêu cầu, FIFO, xoá khỏi buffer; kiểm thử mô hình 20 000 thao tác ngẫu nhiên |
| T02 | R2 | read rỗng + còn writer: ngủ (trạng thái `S`), thức khi có dữ liệu; 4 reader ngủ, mỗi byte chỉ một reader nhận |
| T03 | R3 | read rỗng + không writer: trả 0; reader đang ngủ thức khi writer cuối đóng |
| T04 | R4 | write còn chỗ: lưu nhiều nhất có thể, trả số byte |
| T05 | R5 | write đầy: ngủ đến khi reader giải phóng chỗ |
| T06 | R6 | write ≤ 64 byte nguyên khối; 4 writer × 20 000 bản ghi 2..64 byte không xen kẽ |
| T07 | R7 | `O_NONBLOCK` → `EAGAIN` |
| T08 | R8 | signal khi ngủ → `-ERESTARTSYS` (EINTR khi không `SA_RESTART`, tự khởi động lại khi có `SA_RESTART`) |
| T09 | R9 | con trỏ user lỗi (toàn phần, một phần, đoạn vòng qua cuối ring) → `EFAULT`, buffer không đổi |
| T10 | R10 | `poll()`/`epoll`: POLLIN khi có dữ liệu, POLLOUT khi còn chỗ, đánh thức đúng |
| T11 | R11 | `rmmod` bị từ chối khi còn file mở; gỡ sạch (dev, class, major, kmemleak) |
| T12 | S2, S3 | hai thiết bị, major động, trạng thái độc lập |
| T13 | S3 | tham số `capacity` |
| T14 | S4 | `lseek`/`pread`/`pwrite` → `ESPIPE` |
| T15 | C2 | không ngủ khi giữ lock mà phía đánh thức cần |
| ST1 | C1, R6 | stress 4 writer + 4 reader (threads) ≥ 60 s, dữ liệu tự kiểm chứng |
| ST2 | C1, R6 | stress 6 writer + 6 reader (processes, `fork`) |
| ST3 | C1, S3 | stress đồng thời cả hai thiết bị |
| DM | C3 | toàn bộ dmesg của lần chạy không có oops/BUG/WARNING |

## 6. Thêm test mới

- **Test chức năng:** viết hàm `void tNN(void)` trong file `tests/sbtest/t_*.c` phù hợp, khai báo trong
  `tests/sbtest/tests.h`, thêm một dòng vào bảng `tests[]` trong `tests/sbtest/main.c`,
  rồi thêm một dòng `run_case` vào phần **KẾ HOẠCH TEST** của `run_tests.sh`.
- **Test bằng shell:** viết hàm trong `scripts/cases.sh` và thêm một dòng `run_fn`.
