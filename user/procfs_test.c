#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fcntl.h"
#include "kernel/fs.h"
#include "user/user.h"

static int total_tests = 0;
static int passed_tests = 0;
static int failed_tests = 0;

void
assert_test(int condition, char *test_name)
{
  total_tests++;
  if (condition) {
    passed_tests++;
    printf("[PASS] %s\n", test_name);
  } else {
    failed_tests++;
    printf("[FAIL] %s\n", test_name);
  }
}

static void
pid_to_str(int pid, char *out)
{
  char digits[16];
  int d = 0, pos = 0;

  if (pid <= 0) {
    out[0] = '0';
    out[1] = '\0';
    return;
  }
  while (pid > 0 && d < (int)sizeof(digits)) {
    digits[d++] = '0' + (pid % 10);
    pid /= 10;
  }
  while (d > 0)
    out[pos++] = digits[--d];
  out[pos] = '\0';
}

static void
build_proc_entry_path(int pid, const char *entry, char *out)
{
  const char *prefix = "/proc/";
  char pid_str[16];
  int pos = 0;

  while (*prefix)
    out[pos++] = *prefix++;
  pid_to_str(pid, pid_str);
  for (int i = 0; pid_str[i]; i++)
    out[pos++] = pid_str[i];
  out[pos++] = '/';
  while (*entry)
    out[pos++] = *entry++;
  out[pos] = '\0';
}

// Kiểm thử đọc nội dung file bất kỳ trong /proc
void
test_read_file(char *path, char *test_name)
{
  int fd = open(path, O_RDONLY);
  if (fd < 0) {
    assert_test(0, test_name);
    return;
  }

  char buf[256];
  int n = read(fd, buf, sizeof(buf) - 1);
  close(fd);

  if (n > 0) {
    buf[n] = '\0';
    assert_test(1, test_name);
  } else {
    assert_test(0, test_name);
  }
}

// Kiểm thử trường hợp đọc với buffer dung lượng nhỏ (Chunked read)
void
test_small_buffer(void)
{
  int fd = open("/proc/uptime", O_RDONLY);
  if (fd < 0) {
    assert_test(0, "Doc voi buffer nho (Mo file /proc/uptime)");
    return;
  }

  char buf[4];
  int total_read = 0;
  int n;

  while ((n = read(fd, buf, 3)) > 0) {
    total_read += n;
  }
  close(fd);

  assert_test(total_read > 0, "Doc voi buffer nho (Read chunking)");
}

// Kiểm thử phân giải cây thư mục 2 cấp và fstat
void
test_two_level_lookup(void)
{
  struct stat st;
  int fd;

  // Cấp 0: /proc
  fd = open("/proc", O_RDONLY);
  if (fd < 0 || fstat(fd, &st) < 0 || st.type != T_DIR || st.ino != 9000) {
    assert_test(0, "Lookup /proc va xac dinh T_DIR");
    if (fd >= 0)
      close(fd);
  } else {
    close(fd);
    assert_test(1, "Lookup /proc va xac dinh T_DIR");
  }

  // Cấp 1: /proc/1
  fd = open("/proc/1", O_RDONLY);
  if (fd < 0 || fstat(fd, &st) < 0 || st.type != T_DIR || st.ino != 9100) {
    assert_test(0, "Lookup /proc/1 va xac dinh T_DIR");
    if (fd >= 0)
      close(fd);
  } else {
    close(fd);
    assert_test(1, "Lookup /proc/1 va xac dinh T_DIR");
  }

  // Cấp 2: /proc/1/status
  fd = open("/proc/1/status", O_RDONLY);
  if (fd < 0 || fstat(fd, &st) < 0 || st.type != T_FILE || st.ino != 9200) {
    assert_test(0, "Lookup /proc/1/status va xac dinh T_FILE");
    if (fd >= 0)
      close(fd);
  } else {
    close(fd);
    assert_test(1, "Lookup /proc/1/status va xac dinh T_FILE");
  }

  // Cấp 2: /proc/1/maps
  fd = open("/proc/1/maps", O_RDONLY);
  if (fd < 0 || fstat(fd, &st) < 0 || st.type != T_FILE || st.ino != 9300) {
    assert_test(0, "Lookup /proc/1/maps va xac dinh T_FILE");
    if (fd >= 0)
      close(fd);
  } else {
    close(fd);
    assert_test(1, "Lookup /proc/1/maps va xac dinh T_FILE");
  }

  // Từ chối đường dẫn không tồn tại hoặc vượt quá 2 cấp
  int bad1 = open("/proc/9999", O_RDONLY);
  int bad2 = open("/proc/1/status/extra", O_RDONLY);
  if (bad1 < 0 && bad2 < 0) {
    assert_test(1, "Tu choi duong dan khong hop le / vuot cap");
  } else {
    if (bad1 >= 0)
      close(bad1);
    if (bad2 >= 0)
      close(bad2);
    assert_test(0, "Tu choi duong dan khong hop le / vuot cap");
  }
}
void
test_proc_maps(void)
{
  char path[64];
  char buf_before[512];
  char buf_after[512];
  int pid = getpid();

  // Tạo đường dẫn "/proc/<pid>/maps" cho tiến trình hiện tại (hỗ trợ mọi PID nhiều chữ số)
  build_proc_entry_path(pid, "maps", path);

  // 1. Kiểm tra đọc /proc/<pid>/maps trước khi cấp phát thêm bộ nhớ
  int fd = open(path, O_RDONLY);
  if (fd < 0) {
    printf("FAIL: cannot open %s\n", path);
    exit(1);
  }
  int n1 = read(fd, buf_before, sizeof(buf_before) - 1);
  close(fd);
  if (n1 <= 0) {
    printf("FAIL: empty maps output\n");
    exit(1);
  }
  buf_before[n1] = '\0';

  // 2. Gọi sbrk() mở rộng heap thêm 2 trang (8192 bytes) và kiểm tra thay đổi maps
  if (sbrk(8192) == (char *)-1) {
    printf("FAIL: sbrk failed\n");
    exit(1);
  }

  fd = open(path, O_RDONLY);
  if (fd < 0) {
    printf("FAIL: cannot reopen %s after sbrk\n", path);
    exit(1);
  }
  int n2 = read(fd, buf_after, sizeof(buf_after) - 1);
  close(fd);
  if (n2 <= 0) {
    printf("FAIL: empty maps output after sbrk\n");
    exit(1);
  }
  buf_after[n2] = '\0';

  // Nội dung maps sau khi sbrk() phải thay đổi so với ban đầu
  if (strcmp(buf_before, buf_after) == 0) {
    printf("FAIL: maps did not update after sbrk()\n");
    exit(1);
  }

  // 3. Kiểm tra trường hợp biên: PID không tồn tại
  int bad_fd = open("/proc/99999/maps", O_RDONLY);
  if (bad_fd >= 0) {
    close(bad_fd);
    assert_test(0, "test_proc_maps");
    return;
  }

  assert_test(1, "test_proc_maps");
}
// Kiểm thử duyệt thư mục ảo
void
test_readdir(void)
{
  int fd = open("/proc", O_RDONLY);
  if (fd < 0) {
    assert_test(0, "Duyet thu muc /proc");
    return;
  }

  struct dirent de;
  int has_dot = 0, has_dotdot = 0, has_uptime = 0, has_meminfo = 0,
      has_pid1 = 0;

  while (read(fd, &de, sizeof(de)) == sizeof(de)) {
    if (strcmp(de.name, ".") == 0)
      has_dot = 1;
    else if (strcmp(de.name, "..") == 0)
      has_dotdot = 1;
    else if (strcmp(de.name, "uptime") == 0)
      has_uptime = 1;
    else if (strcmp(de.name, "meminfo") == 0)
      has_meminfo = 1;
    else if (strcmp(de.name, "1") == 0)
      has_pid1 = 1;
  }
  close(fd);

  int proc_ok = has_dot && has_dotdot && has_uptime && has_meminfo && has_pid1;
  assert_test(proc_ok, "Duyet thu muc /proc (., .., uptime, meminfo, PID)");

  // Duyệt /proc/1
  fd = open("/proc/1", O_RDONLY);
  if (fd < 0) {
    assert_test(0, "Duyet thu muc /proc/1");
    return;
  }

  has_dot = 0;
  has_dotdot = 0;
  int has_status = 0, has_maps = 0, has_nice = 0;

  while (read(fd, &de, sizeof(de)) == sizeof(de)) {
    if (strcmp(de.name, ".") == 0)
      has_dot = 1;
    else if (strcmp(de.name, "..") == 0)
      has_dotdot = 1;
    else if (strcmp(de.name, "status") == 0)
      has_status = 1;
    else if (strcmp(de.name, "maps") == 0)
      has_maps = 1;
    else if (strcmp(de.name, "nice") == 0)
      has_nice = 1;
  }
  close(fd);

  int pid1_ok = has_dot && has_dotdot && has_status && has_maps && has_nice;
  assert_test(pid1_ok, "Duyet thu muc /proc/1 (., .., status, maps, nice)");
}

// Kiểm thử từ chối các thao tác ghi / sửa đổi trên ProcFS và VFS hooks
void
test_read_only_protection(void)
{
  int w1 = open("/proc/uptime", O_WRONLY);
  int w2 = open("/proc/uptime", O_RDWR);
  int w3 = open("/proc/uptime", O_CREATE | O_RDONLY);
  int w4 = open("/proc/uptime", O_TRUNC | O_RDONLY);
  int w5 = open("/proc/1/status", O_WRONLY);
  int w6 = open("/proc/newfile", O_CREATE | O_RDWR);

  if (w1 >= 0)
    close(w1);
  if (w2 >= 0)
    close(w2);
  if (w3 >= 0)
    close(w3);
  if (w4 >= 0)
    close(w4);
  if (w5 >= 0)
    close(w5);
  if (w6 >= 0)
    close(w6);

  int open_flags_blocked =
    (w1 < 0 && w2 < 0 && w3 < 0 && w4 < 0 && w5 < 0 && w6 < 0);
  assert_test(open_flags_blocked, "Tu choi O_WRONLY/O_RDWR/O_CREATE/O_TRUNC");

  int unl = unlink("/proc/uptime");
  int mkd = mkdir("/proc/newdir");
  int lnk = link("/proc/uptime", "uptimelink");

  assert_test(unl < 0, "Chan thao tac unlink /proc");
  assert_test(mkd < 0, "Chan thao tac mkdir /proc");
  assert_test(lnk < 0, "Chan thao tac link /proc");
}

// Kiểm thử rò rỉ Inode cache (NINODE = 50, lặp 1.000 lần mở và đóng)
void
test_inode_cache_leak(void)
{
  int ok = 1;
  for (int i = 0; i < 1000; i++) {
    int fd1 = open("/proc/uptime", O_RDONLY);
    int fd2 = open("/proc/meminfo", O_RDONLY);
    int fd3 = open("/proc/1/status", O_RDONLY);
    int fd4 = open("/proc/1/maps", O_RDONLY);
    if (fd1 < 0 || fd2 < 0 || fd3 < 0 || fd4 < 0) {
      ok = 0;
      if (fd1 >= 0)
        close(fd1);
      if (fd2 >= 0)
        close(fd2);
      if (fd3 >= 0)
        close(fd3);
      if (fd4 >= 0)
        close(fd4);
      break;
    }
    close(fd1);
    close(fd2);
    close(fd3);
    close(fd4);
  }
  assert_test(ok, "Khong ro ri Inode cache (lap 1000 lan mo/dong file)");
}

// Kiểm thử tính năng sinh danh sách thư mục động theo p->state != UNUSED
void
test_dynamic_proc_listing(void)
{
  int pipefd[2];
  if (pipe(pipefd) < 0) {
    assert_test(0, "Tao pipe cho kiem thu dong");
    return;
  }

  int pid = fork();
  if (pid < 0) {
    assert_test(0, "Fork tien trinh kiem thu dong");
    close(pipefd[0]);
    close(pipefd[1]);
    return;
  }

  if (pid == 0) {
    // Tiến trình con: đợi cha báo tín hiệu qua pipe rồi thoát
    close(pipefd[1]);
    char ch;
    read(pipefd[0], &ch, 1);
    close(pipefd[0]);
    exit(0);
  }

  // Tiến trình cha:
  close(pipefd[0]);

  // Chuyển số PID của con thành chuỗi
  char pid_str[16];
  pid_to_str(pid, pid_str);

  // Bước 1: Khi tiến trình con đang chạy (state != UNUSED), quét /proc PHẢI thấy thư mục PID
  int fd = open("/proc", O_RDONLY);
  int found_child_while_running = 0;
  if (fd >= 0) {
    struct dirent de;
    while (read(fd, &de, sizeof(de)) == sizeof(de)) {
      if (strcmp(de.name, pid_str) == 0) {
        found_child_while_running = 1;
        break;
      }
    }
    close(fd);
  }

  // Bước 2: Báo cho tiến trình con thoát và gọi wait(0) để dọn dẹp state về UNUSED
  write(pipefd[1], "x", 1);
  close(pipefd[1]);
  wait(0);

  // Bước 3: Sau khi con đã thoát hoàn toàn (state == UNUSED), quét /proc KHÔNG CÒN thấy PID
  fd = open("/proc", O_RDONLY);
  int found_child_after_exit = 0;
  if (fd >= 0) {
    struct dirent de;
    while (read(fd, &de, sizeof(de)) == sizeof(de)) {
      if (strcmp(de.name, pid_str) == 0) {
        found_child_after_exit = 1;
        break;
      }
    }
    close(fd);
  }

  int dynamic_ok =
    (found_child_while_running == 1) && (found_child_after_exit == 0);
  assert_test(dynamic_ok, "Sinh danh sach dong /proc theo p->state != UNUSED");
}

static int
read_proc_rtime(int pid)
{
  char path[64];
  char buf[256];
  int fd, n;

  build_proc_entry_path(pid, "status", path);
  fd = open(path, O_RDONLY);
  if (fd < 0)
    return -1;

  n = read(fd, buf, sizeof(buf) - 1);
  close(fd);
  if (n <= 0)
    return -1;
  buf[n] = '\0';

  const char *key = "Rtime:";
  for (int i = 0; buf[i] != '\0'; i++) {
    if (i == 0 || buf[i - 1] == '\n') {
      int j = 0;
      while (key[j] && buf[i + j] == key[j])
        j++;
      if (key[j] == '\0') {
        int k = i + j;
        while (buf[k] == ' ' || buf[k] == '\t')
          k++;
        if (buf[k] < '0' || buf[k] > '9')
          return -1;
        int val = 0;
        while (buf[k] >= '0' && buf[k] <= '9') {
          val = val * 10 + (buf[k] - '0');
          k++;
        }
        return val;
      }
    }
  }
  return -1;
}

void
test_proc_rtime(void)
{
  int mypid = getpid();
  int rt_before = read_proc_rtime(mypid);
  int bad_rt = read_proc_rtime(99999);
  assert_test(rt_before >= 0 && bad_rt < 0,
              "Doc truong Rtime trong /proc/<pid>/status");

  // Đốt CPU trong vài timer ticks để xác nhận clockintr cập nhật p->rtime
  volatile uint64 spin = 0;
  int t0 = uptime();
  while (uptime() - t0 < 6) {
    spin++;
  }
  (void)spin;
  int rt_after = read_proc_rtime(mypid);
  assert_test(rt_after > rt_before, "rtime tang khi tien trinh chay CPU");

  // Kiểm tra reset rtime = 0 khi allocproc() và không tăng khi đang SLEEPING
  int pfd[2];
  int sleep_ok = 0;
  if (pipe(pfd) == 0) {
    int cpid = fork();
    if (cpid == 0) {
      close(pfd[0]);
      write(pfd[1], "r", 1);
      close(pfd[1]);
      pause(6);
      exit(0);
    } else if (cpid > 0) {
      char ch = 0;
      close(pfd[1]);
      read(pfd[0], &ch, 1);
      close(pfd[0]);
      pause(1);
      int rt_s1 = read_proc_rtime(cpid);
      pause(3);
      int rt_s2 = read_proc_rtime(cpid);
      wait(0);
      if (rt_s1 >= 0 && rt_s1 <= 2 && rt_s2 >= rt_s1 && (rt_s2 - rt_s1) <= 1) {
        sleep_ok = 1;
      }
    }
  }
  assert_test(sleep_ok, "rtime duoc reset khi fork va khong tang khi sleep");

  // Kiểm thử đa tiến trình chạy CPU đồng thời (an toàn SMP)
  int wpipe[2];
  int smp_ok = 0;
  if (pipe(wpipe) == 0) {
    for (int w = 0; w < 2; w++) {
      int wpid = fork();
      if (wpid == 0) {
        close(wpipe[0]);
        volatile uint64 work = 0;
        int start = uptime();
        while (uptime() - start < 5) {
          work++;
        }
        (void)work;
        int rt = read_proc_rtime(getpid());
        write(wpipe[1], &rt, sizeof(rt));
        close(wpipe[1]);
        exit(0);
      }
    }
    close(wpipe[1]);
    int r1 = -1, r2 = -1;
    read(wpipe[0], &r1, sizeof(r1));
    read(wpipe[0], &r2, sizeof(r2));
    close(wpipe[0]);
    wait(0);
    wait(0);
    if (r1 > 0 && r2 > 0)
      smp_ok = 1;
  }
  assert_test(smp_ok, "Cap nhat rtime doc lap cho nhieu tien trinh SMP");
}

static int
read_proc_nice(int pid, int *out_val)
{
  char path[64];
  char buf[32];
  int fd, n;

  build_proc_entry_path(pid, "nice", path);
  fd = open(path, O_RDONLY);
  if (fd < 0)
    return -1;
  n = read(fd, buf, sizeof(buf) - 1);
  close(fd);
  if (n <= 0)
    return -1;
  buf[n] = '\0';

  int i = 0, neg = 0, val = 0;
  if (buf[i] == '-') {
    neg = 1;
    i++;
  }
  if (buf[i] < '0' || buf[i] > '9')
    return -1;
  while (buf[i] >= '0' && buf[i] <= '9') {
    val = val * 10 + (buf[i] - '0');
    i++;
  }
  *out_val = neg ? -val : val;
  return 0;
}

static int
write_proc_nice_flags(int pid, const char *str, int flags)
{
  char path[64];
  build_proc_entry_path(pid, "nice", path);
  int fd = open(path, flags);
  if (fd < 0)
    return -1;
  int len = strlen(str);
  int w = write(fd, str, len);
  close(fd);
  return (w == len) ? 0 : -1;
}

void
test_proc_nice(void)
{
  struct stat st;
  int fd = open("/proc/1/nice", O_RDONLY);
  int lookup_ok =
    (fd >= 0 && fstat(fd, &st) == 0 && st.type == T_FILE && st.ino == 9400);
  if (fd >= 0)
    close(fd);
  assert_test(lookup_ok, "Lookup /proc/1/nice va xac dinh T_FILE (ino 9400)");

  int mypid = getpid();
  int val = -999;
  int def_ok = (read_proc_nice(mypid, &val) == 0 && val == 0);
  assert_test(def_ok, "Doc gia tri nice mac dinh = 0");

  // Mô phỏng ghi qua echo redirection (O_WRONLY | O_CREATE | O_TRUNC) với số âm & dương
  int rw_ok = 1;
  if (write_proc_nice_flags(mypid, "-10\n", O_WRONLY | O_CREATE | O_TRUNC) <
        0 ||
      read_proc_nice(mypid, &val) < 0 || val != -10)
    rw_ok = 0;
  if (write_proc_nice_flags(mypid, "19\n", O_WRONLY | O_CREATE | O_TRUNC) < 0 ||
      read_proc_nice(mypid, &val) < 0 || val != 19)
    rw_ok = 0;

  // Kiểm tra hành vi 2 lần write() của user/echo.c: write("7") rồi write("\n")
  char path[64];
  build_proc_entry_path(mypid, "nice", path);
  int efd = open(path, O_WRONLY | O_CREATE | O_TRUNC);
  if (efd < 0 || write(efd, "7", 1) != 1 || write(efd, "\n", 1) != 1)
    rw_ok = 0;
  if (efd >= 0)
    close(efd);
  if (read_proc_nice(mypid, &val) < 0 || val != 7)
    rw_ok = 0;
  assert_test(rw_ok, "Cap nhat /proc/<pid>/nice giong echo (> va so am/duong)");

  // Kiểm tra từ chối tham số sai biên / sai định dạng / PID không tồn tại
  int inv_ok = 1;
  if (write_proc_nice_flags(mypid, "20\n", O_WRONLY) == 0)
    inv_ok = 0;
  if (write_proc_nice_flags(mypid, "-21\n", O_WRONLY) == 0)
    inv_ok = 0;
  if (write_proc_nice_flags(mypid, "abc\n", O_WRONLY) == 0)
    inv_ok = 0;
  if (write_proc_nice_flags(mypid, "5xyz\n", O_WRONLY) == 0)
    inv_ok = 0;
  if (read_proc_nice(mypid, &val) < 0 || val != 7)
    inv_ok = 0;
  int bad_pid = open("/proc/99999/nice", O_WRONLY | O_CREATE | O_TRUNC);
  if (bad_pid >= 0) {
    close(bad_pid);
    inv_ok = 0;
  }
  assert_test(inv_ok,
              "Tu choi nice ngoai bien (-20..19), sai cu phap va PID ao");

  // Khôi phục nice = 0 trước khi chạy test lập lịch
  write_proc_nice_flags(mypid, "0\n", O_WRONLY);

  // Kiểm thử bộ lập lịch ưu tiên (3 worker nice=-15 vs 3 worker nice=15)
  // Dùng 6 worker (> 4 CPU) để tạo cạnh tranh CPU thật trên cả CPUS=1 và CPUS=4.
  int gate[2], res[2];
  int sched_ok = 0;
  if (pipe(gate) == 0 && pipe(res) == 0) {
    for (int i = 0; i < 6; i++) {
      int is_high = (i < 3);
      int pid = fork();
      if (pid == 0) {
        close(gate[1]);
        close(res[0]);
        write_proc_nice_flags(getpid(), is_high ? "-15\n" : "15\n", O_WRONLY);
        char go = 0;
        read(gate[0], &go, 1);
        close(gate[0]);

        volatile uint64 work = 0;
        int start = uptime();
        while (uptime() - start < 15) {
          work++;
        }
        (void)work;

        int msg[2];
        msg[0] = is_high;
        msg[1] = read_proc_rtime(getpid());
        write(res[1], msg, sizeof(msg));
        close(res[1]);
        exit(0);
      }
    }
    close(gate[0]);
    close(res[1]);
    for (int i = 0; i < 6; i++)
      write(gate[1], "g", 1);
    close(gate[1]);

    int sum_high = 0, sum_low = 0;
    int all_ran = 1;
    for (int i = 0; i < 6; i++) {
      int msg[2] = {-1, -1};
      if (read(res[0], msg, sizeof(msg)) != sizeof(msg) || msg[1] < 0)
        all_ran = 0;
      else if (msg[0])
        sum_high += msg[1];
      else
        sum_low += msg[1];
    }
    close(res[0]);
    for (int i = 0; i < 6; i++)
      wait(0);

    if (all_ran && sum_high > sum_low && sum_low >= 0)
      sched_ok = 1;
  }
  assert_test(sched_ok,
              "Bo lap lich scheduler uu tien tien trinh co nice thap");
}

static int
contains_substr(const char *hay, const char *needle)
{
  int nlen = strlen(needle);
  if (nlen == 0)
    return 1;
  for (int i = 0; hay[i] != '\0'; i++) {
    int j = 0;
    while (j < nlen && hay[i + j] == needle[j])
      j++;
    if (j == nlen)
      return 1;
  }
  return 0;
}

static int
is_all_digits_str(const char *s)
{
  if (*s == '\0')
    return 0;
  while (*s) {
    if (*s < '0' || *s > '9')
      return 0;
    s++;
  }
  return 1;
}

static int
is_valid_proc_entry(const char *name)
{
  if (strcmp(name, ".") == 0 || strcmp(name, "..") == 0 ||
      strcmp(name, "uptime") == 0 || strcmp(name, "meminfo") == 0 ||
      strcmp(name, "processes") == 0) {
    return 1;
  }
  return is_all_digits_str(name) && atoi(name) > 0;
}

// Chạy lệnh user-space (vd: ls /proc, cat /proc/...) và thu toàn bộ stdout
static int
run_cmd_capture(const char *prog, char *argv[], char *out, int max)
{
  int pfd[2];
  if (pipe(pfd) < 0)
    return -1;

  int pid = fork();
  if (pid < 0) {
    close(pfd[0]);
    close(pfd[1]);
    return -1;
  }

  if (pid == 0) {
    close(pfd[0]);
    close(1);
    if (dup(pfd[1]) != 1)
      exit(1);
    close(pfd[1]);
    exec(prog, argv);
    exit(1);
  }

  close(pfd[1]);
  int total = 0;
  while (total < max - 1) {
    int n = read(pfd[0], out + total, max - 1 - total);
    if (n <= 0)
      break;
    total += n;
  }
  out[total] = '\0';
  close(pfd[0]);

  int status = -1;
  if (wait(&status) < 0 || status != 0)
    return -1;
  return total;
}

// Kiểm thử đồng thời & nhất quán (Task 01 - Week 7):
// Nhiều tiến trình fork/exec/sbrk/exit liên tục trong khi ls và cat /proc chạy.
void
test_concurrency_consistency(void)
{
  // Phần 1: Bão fork/exit song song với thực thi lệnh `ls /proc` và `cat /proc/*`
  int storm_pids[3];
  int storm_ok = 1;
  for (int w = 0; w < 3; w++) {
    int pid = fork();
    if (pid < 0) {
      storm_ok = 0;
      storm_pids[w] = -1;
      break;
    }
    if (pid == 0) {
      for (int iter = 0; iter < 25; iter++) {
        int cpid = fork();
        if (cpid == 0) {
          sbrk(4096);
          exit(0);
        } else if (cpid > 0) {
          wait(0);
        }
      }
      exit(0);
    }
    storm_pids[w] = pid;
  }

  int cli_ok = storm_ok;
  char out[1024];
  for (int round = 0; round < 6 && cli_ok; round++) {
    char *ls_argv[] = {"ls", "/proc", 0};
    if (run_cmd_capture("ls", ls_argv, out, sizeof(out)) <= 0 ||
        !contains_substr(out, "uptime") || !contains_substr(out, "meminfo") ||
        !contains_substr(out, "1")) {
      cli_ok = 0;
      break;
    }

    char *cat_up[] = {"cat", "/proc/uptime", 0};
    if (run_cmd_capture("cat", cat_up, out, sizeof(out)) <= 0 || out[0] < '0' ||
        out[0] > '9') {
      cli_ok = 0;
      break;
    }

    char *cat_mem[] = {"cat", "/proc/meminfo", 0};
    if (run_cmd_capture("cat", cat_mem, out, sizeof(out)) <= 0 ||
        !contains_substr(out, "MemTotal:") ||
        !contains_substr(out, "MemFree:")) {
      cli_ok = 0;
      break;
    }

    char *cat_procs[] = {"cat", "/proc/processes", 0};
    if (run_cmd_capture("cat", cat_procs, out, sizeof(out)) <= 0 ||
        !contains_substr(out, "PID STATE SIZE NAME")) {
      cli_ok = 0;
      break;
    }
  }

  for (int w = 0; w < 3; w++) {
    if (storm_pids[w] > 0) {
      int st = -1;
      if (wait(&st) < 0 || st != 0)
        cli_ok = 0;
    }
  }
  assert_test(cli_ok, "Dong thoi ls /proc va cat /proc khi fork/exit lien tuc");

  // Phần 2: Bão fork/exec/exit song song với readdir + đọc status/maps/nice trên SMP
  int mypid = getpid();
  char mypid_str[16];
  pid_to_str(mypid, mypid_str);

  int exec_storm[3];
  int cons_ok = 1;
  for (int w = 0; w < 3; w++) {
    int pid = fork();
    if (pid < 0) {
      cons_ok = 0;
      exec_storm[w] = -1;
      break;
    }
    if (pid == 0) {
      for (int iter = 0; iter < 15; iter++) {
        int cpid = fork();
        if (cpid == 0) {
          int sink[2];
          if (pipe(sink) == 0) {
            close(1);
            dup(sink[1]);
            close(sink[0]);
            close(sink[1]);
          }
          char *echo_argv[] = {"echo", "ok", 0};
          exec("echo", echo_argv);
          exit(1);
        } else if (cpid > 0) {
          wait(0);
        }
      }
      exit(0);
    }
    exec_storm[w] = pid;
  }

  int readers[2];
  for (int r = 0; r < 2; r++) {
    int rpid = fork();
    if (rpid < 0) {
      cons_ok = 0;
      readers[r] = -1;
      break;
    }
    if (rpid == 0) {
      int ok = 1;
      for (int pass = 0; pass < 15 && ok; pass++) {
        int fd = open("/proc", O_RDONLY);
        if (fd < 0) {
          ok = 0;
          break;
        }
        struct dirent de;
        int has_dot = 0, has_dotdot = 0, has_up = 0, has_mem = 0, has_p1 = 0,
            has_self = 0;
        while (read(fd, &de, sizeof(de)) == sizeof(de)) {
          if (de.inum == 0)
            continue;
          char name[DIRSIZ + 1];
          memmove(name, de.name, DIRSIZ);
          name[DIRSIZ] = '\0';
          if (!is_valid_proc_entry(name)) {
            ok = 0;
            break;
          }
          if (strcmp(name, ".") == 0)
            has_dot = 1;
          else if (strcmp(name, "..") == 0)
            has_dotdot = 1;
          else if (strcmp(name, "uptime") == 0)
            has_up = 1;
          else if (strcmp(name, "meminfo") == 0)
            has_mem = 1;
          else if (strcmp(name, "1") == 0)
            has_p1 = 1;
          else if (strcmp(name, mypid_str) == 0)
            has_self = 1;

          if (is_all_digits_str(name)) {
            int p = atoi(name);
            char path[64];
            char buf[256];

            build_proc_entry_path(p, "status", path);
            int sfd = open(path, O_RDONLY);
            if (sfd >= 0) {
              int n = read(sfd, buf, sizeof(buf) - 1);
              close(sfd);
              if (n > 0) {
                buf[n] = '\0';
                if (!contains_substr(buf, "Pid:"))
                  ok = 0;
              }
            }

            build_proc_entry_path(p, "maps", path);
            int mfd = open(path, O_RDONLY);
            if (mfd >= 0) {
              int n = read(mfd, buf, sizeof(buf) - 1);
              close(mfd);
              if (n > 0) {
                buf[n] = '\0';
                if (!contains_substr(buf, "0x"))
                  ok = 0;
              }
            }

            build_proc_entry_path(p, "nice", path);
            int nfd = open(path, O_RDONLY);
            if (nfd >= 0) {
              int n = read(nfd, buf, sizeof(buf) - 1);
              close(nfd);
              if (n > 0) {
                buf[n] = '\0';
                if (buf[0] != '-' && (buf[0] < '0' || buf[0] > '9'))
                  ok = 0;
              }
            }
          }
        }
        close(fd);
        if (!has_dot || !has_dotdot || !has_up || !has_mem || !has_p1 ||
            !has_self) {
          ok = 0;
        }
      }
      exit(ok ? 0 : 1);
    }
    readers[r] = rpid;
  }

  for (int r = 0; r < 2; r++) {
    if (readers[r] > 0) {
      int st = -1;
      if (wait(&st) < 0 || st != 0)
        cons_ok = 0;
    }
  }
  for (int w = 0; w < 3; w++) {
    if (exec_storm[w] > 0) {
      int st = -1;
      if (wait(&st) < 0 || st != 0)
        cons_ok = 0;
    }
  }
  assert_test(
    cons_ok,
    "Nhat quan /proc (readdir, status, maps, nice) khi fork/exec/exit SMP");
}

// Kiểm thử an toàn tái sử dụng slot PID khi fd đang mở và các đường dẫn biên
void
test_pid_reuse_and_edge_paths(void)
{
  // 1. Giữ fd mở tới /proc/<child>/status, maps, nice rồi cho con thoát và tái sử dụng slot
  int gate[2];
  int stale_ok = 0;
  if (pipe(gate) == 0) {
    int cpid = fork();
    if (cpid == 0) {
      close(gate[1]);
      char ch;
      read(gate[0], &ch, 1);
      close(gate[0]);
      exit(0);
    }
    if (cpid > 0) {
      close(gate[0]);
      char spath[64], mpath[64], npath[64];
      build_proc_entry_path(cpid, "status", spath);
      build_proc_entry_path(cpid, "maps", mpath);
      build_proc_entry_path(cpid, "nice", npath);

      int sfd = open(spath, O_RDONLY);
      int mfd = open(mpath, O_RDONLY);
      int nfd = open(npath, O_RDWR);

      write(gate[1], "x", 1);
      close(gate[1]);
      wait(0);

      // Tạo nhiều tiến trình mới để ép tái sử dụng slot trong proc[]
      int p2[2];
      if (pipe(p2) == 0) {
        int npid = fork();
        if (npid == 0) {
          close(p2[1]);
          char ch;
          read(p2[0], &ch, 1);
          close(p2[0]);
          exit(0);
        }
        if (npid > 0) {
          close(p2[0]);
          char tmp[64];
          int r_s = (sfd >= 0) ? read(sfd, tmp, sizeof(tmp)) : -1;
          int r_m = (mfd >= 0) ? read(mfd, tmp, sizeof(tmp)) : -1;
          int r_n = (nfd >= 0) ? read(nfd, tmp, sizeof(tmp)) : -1;
          int w_n = (nfd >= 0) ? write(nfd, "5\n", 2) : 0;
          stale_ok = (sfd >= 0 && mfd >= 0 && nfd >= 0 && r_s == 0 &&
                      r_m == 0 && r_n == 0 && w_n < 0);
          write(p2[1], "y", 1);
          close(p2[1]);
          wait(0);
        }
      }
      if (sfd >= 0)
        close(sfd);
      if (mfd >= 0)
        close(mfd);
      if (nfd >= 0)
        close(nfd);
    }
  }
  assert_test(stale_ok,
              "Khong doc/ghi nham PID moi khi tai su dung slot proc[]");

  // 2. Từ chối thành phần đường dẫn dài quá DIRSIZ và đường dẫn tương đối trong subdir
  int overlong_ok = (open("/proc/1234567890123456/status", O_RDONLY) < 0) &&
                    (open("/proc/abcdefghijklmnop", O_RDONLY) < 0);
  assert_test(overlong_ok, "Tu choi thanh phan duong dan dai qua DIRSIZ");

  int rel_ok = 0;
  if (mkdir("pt_subdir") == 0) {
    int pid = fork();
    if (pid == 0) {
      if (chdir("pt_subdir") == 0) {
        int bad_rel = open("proc/uptime", O_RDONLY);
        int lfd = open("proc", O_CREATE | O_RDWR);
        int w_ok = 0;
        if (lfd >= 0) {
          write(lfd, "local", 5);
          close(lfd);
          lfd = open("proc", O_RDONLY);
          char lbuf[16];
          int ln = (lfd >= 0) ? read(lfd, lbuf, sizeof(lbuf) - 1) : -1;
          if (lfd >= 0)
            close(lfd);
          if (ln == 5) {
            lbuf[5] = '\0';
            w_ok = (strcmp(lbuf, "local") == 0);
          }
          unlink("proc");
        }
        exit((bad_rel < 0 && w_ok) ? 0 : 1);
      }
      exit(1);
    }
    int st = -1;
    wait(&st);
    unlink("pt_subdir");
    rel_ok = (st == 0);
  }
  assert_test(rel_ok,
              "Khong nham duong dan tuong doi 'proc' trong thu muc con");

  // 3. Từ chối PID tràn số 32-bit, số 0 đứng đầu và PID 0
  int pid_ovf_ok = (open("/proc/4294967297/status", O_RDONLY) < 0) &&
                   (open("/proc/2147483648/status", O_RDONLY) < 0) &&
                   (open("/proc/01/status", O_RDONLY) < 0) &&
                   (open("/proc/0/status", O_RDONLY) < 0);
  assert_test(pid_ovf_ok, "Tu choi PID tran 32-bit, leading zero va PID 0");

  // 4. Chuẩn hóa '.' và '..' trong /proc (và chặn '..' từ file thường)
  int dot_ok = 1;
  int f1 = open("/proc/./1/nice", O_RDONLY);
  int f2 = open("/proc/1/../uptime", O_RDONLY);
  int f3 = open("/proc/../README", O_RDONLY);
  int f4 = open("/proc/1/status/..", O_RDONLY);
  int f5 = open("/proc/1/../../proc/1/status", O_RDONLY);
  if (f1 < 0 || f2 < 0 || f3 < 0 || f4 >= 0 || f5 < 0)
    dot_ok = 0;
  if (f1 >= 0)
    close(f1);
  if (f2 >= 0)
    close(f2);
  if (f3 >= 0)
    close(f3);
  if (f4 >= 0)
    close(f4);
  if (f5 >= 0)
    close(f5);
  char lsbuf[1024];
  char *ls_p1[] = {"ls", "/proc/1/..", 0};
  if (run_cmd_capture("ls", ls_p1, lsbuf, sizeof(lsbuf)) <= 0 ||
      contains_substr(lsbuf, "cannot stat") ||
      !contains_substr(lsbuf, "uptime"))
    dot_ok = 0;
  char *ls_root[] = {"ls", "/proc/..", 0};
  if (run_cmd_capture("ls", ls_root, lsbuf, sizeof(lsbuf)) <= 0 ||
      contains_substr(lsbuf, "cannot stat") ||
      !contains_substr(lsbuf, "README"))
    dot_ok = 0;
  assert_test(dot_ok, "Chuan hoa duong dan '.' va '..' trong /proc");
}

// Kiểm thử tích hợp công cụ user-space ps và top
void
test_ps_and_top_tools(void)
{
  char out[1024];
  char *ps_argv[] = {"ps", 0};
  int n1 = run_cmd_capture("ps", ps_argv, out, sizeof(out));
  int ps_ok =
    (n1 > 0 && contains_substr(out, "PID") && contains_substr(out, "PPID") &&
     contains_substr(out, "STATE") && contains_substr(out, "init"));
  assert_test(ps_ok, "Cong cu ps hien thi dung bang tien trinh");

  char *top_argv[] = {"top", "1", "10", 0};
  int n2 = run_cmd_capture("top", top_argv, out, sizeof(out));
  int top_ok =
    (n2 > 0 && contains_substr(out, "XV6 TOP") &&
     contains_substr(out, "MemFree:") && contains_substr(out, "CPU total:"));
  assert_test(top_ok, "Cong cu top chay va hien thi CPU%/MemFree");
}

int
main(int argc, char *argv[])
{
  printf("=======================================\n");
  printf("     BO KIEM THU PROCFS (XV6)          \n");
  printf("=======================================\n");

  test_read_file("/proc/uptime", "Doc file /proc/uptime");
  test_read_file("/proc/meminfo", "Doc file /proc/meminfo");
  test_read_file("/proc/processes", "Doc file /proc/processes");
  test_read_file("/proc/1/status", "Doc file /proc/1/status");
  test_read_file("/proc/1/maps", "Doc file /proc/1/maps");
  test_small_buffer();
  test_two_level_lookup();
  test_readdir();
  test_dynamic_proc_listing();
  test_read_only_protection();
  test_inode_cache_leak();
  test_proc_maps();
  test_proc_rtime();
  test_proc_nice();
  test_concurrency_consistency();
  test_pid_reuse_and_edge_paths();
  test_ps_and_top_tools();
  printf("=======================================\n");
  printf("Summary: %d/%d PASSED, %d FAILED\n", passed_tests, total_tests,
         failed_tests);
  printf("=======================================\n");
  exit(failed_tests > 0 ? 1 : 0);
}
