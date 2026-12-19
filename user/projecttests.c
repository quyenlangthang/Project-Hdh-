#include "kernel/types.h"
#include "kernel/stat.h"
#include "kernel/fs.h"
#include "kernel/fcntl.h"
#include "user/user.h"

static int total_tests = 0;
static int passed_tests = 0;
static int failed_tests = 0;

static void
check(int cond, const char *name)
{
  total_tests++;
  if (cond) {
    passed_tests++;
    printf("[PASS] (%d) %s\n", total_tests, name);
  } else {
    failed_tests++;
    printf("[FAIL] (%d) %s\n", total_tests, name);
  }
}

static int
contains_str(const char *haystack, const char *needle)
{
  int nlen = strlen(needle);
  if (nlen == 0)
    return 1;
  for (int i = 0; haystack[i] != '\0'; i++) {
    int j = 0;
    while (j < nlen && haystack[i + j] == needle[j])
      j++;
    if (j == nlen)
      return 1;
  }
  return 0;
}

static int
parse_meminfo_val(const char *buf, const char *key)
{
  int klen = strlen(key);
  for (int i = 0; buf[i] != '\0'; i++) {
    int match = 1;
    for (int j = 0; j < klen; j++) {
      if (buf[i + j] != key[j]) {
        match = 0;
        break;
      }
    }
    if (match) {
      return atoi(buf + i + klen);
    }
  }
  return -1;
}

static int
read_resource_snapshot(int *free_pages, int *free_inodes)
{
  char buf[256];
  int fd = open("/proc/meminfo", O_RDONLY);
  if (fd < 0)
    return -1;
  int n = read(fd, buf, sizeof(buf) - 1);
  close(fd);
  if (n <= 0)
    return -1;
  buf[n] = '\0';

  *free_pages = parse_meminfo_val(buf, "FreePages: ");
  *free_inodes = parse_meminfo_val(buf, "FreeInodes: ");
  if (*free_pages < 0 || *free_inodes < 0)
    return -1;
  return 0;
}

static void
build_proc_path(char *dst, int pid, const char *suffix)
{
  int pos = 0;
  const char *p = "/proc/";
  while (*p)
    dst[pos++] = *p++;

  char digits[16];
  int d = 0;
  if (pid == 0) {
    digits[d++] = '0';
  } else {
    while (pid > 0) {
      digits[d++] = '0' + (pid % 10);
      pid /= 10;
    }
  }
  while (d > 0)
    dst[pos++] = digits[--d];

  while (*suffix)
    dst[pos++] = *suffix++;
  dst[pos] = '\0';
}

// --- Nhom 1: He thong tep (Filesystem) ---

static void
test_fs_suite(void)
{
  // 1. Tao, ghi, doc, xoa file
  int fd = open("pt_file1", O_CREATE | O_RDWR);
  int ok1 = (fd >= 0);
  if (fd >= 0) {
    ok1 = ok1 && (write(fd, "xv6test", 7) == 7);
    close(fd);
    fd = open("pt_file1", O_RDONLY);
    char buf[16];
    int n = (fd >= 0) ? read(fd, buf, sizeof(buf) - 1) : -1;
    if (fd >= 0)
      close(fd);
    if (n == 7) {
      buf[7] = '\0';
      ok1 = ok1 && (strcmp(buf, "xv6test") == 0);
    } else {
      ok1 = 0;
    }
    unlink("pt_file1");
  }
  check(ok1, "FS: create, write, read, and unlink file");

  // 2. O_TRUNC ghi de file cu
  fd = open("pt_trunc", O_CREATE | O_RDWR);
  if (fd >= 0) {
    write(fd, "1234567890", 10);
    close(fd);
  }
  fd = open("pt_trunc", O_CREATE | O_TRUNC | O_RDWR);
  int ok2 = 0;
  if (fd >= 0) {
    write(fd, "ab", 2);
    close(fd);
    struct stat st;
    if (stat("pt_trunc", &st) == 0 && st.size == 2)
      ok2 = 1;
    unlink("pt_trunc");
  }
  check(ok2, "FS: O_TRUNC resets file size");

  // 3. Tao thu muc va xoa thu muc rong
  int ok3 = (mkdir("pt_dir") == 0 && unlink("pt_dir") == 0);
  check(ok3, "FS: mkdir and unlink empty directory");

  // 4. Tu choi xoa thu muc khong rong
  int ok4 = 0;
  if (mkdir("pt_dir2") == 0) {
    fd = open("pt_dir2/f", O_CREATE | O_RDWR);
    if (fd >= 0)
      close(fd);
    if (unlink("pt_dir2") < 0)
      ok4 = 1;
    unlink("pt_dir2/f");
    unlink("pt_dir2");
  }
  check(ok4, "FS: reject unlink non-empty directory");

  // 5. Hard link va dem nlink
  int ok5 = 0;
  fd = open("pt_orig", O_CREATE | O_RDWR);
  if (fd >= 0) {
    write(fd, "lnk", 3);
    close(fd);
    if (link("pt_orig", "pt_link") == 0) {
      struct stat st;
      if (stat("pt_link", &st) == 0 && st.nlink == 2)
        ok5 = 1;
      unlink("pt_orig");
      if (stat("pt_link", &st) == 0 && st.nlink == 1)
        ok5 = ok5 && 1;
      else
        ok5 = 0;
      unlink("pt_link");
    } else {
      unlink("pt_orig");
    }
  }
  check(ok5, "FS: hard link and nlink reference count");

  // 6. dup() chia se file descriptor
  int ok6 = 0;
  fd = open("pt_dup", O_CREATE | O_RDWR);
  if (fd >= 0) {
    int fd2 = dup(fd);
    if (fd2 >= 0) {
      write(fd, "A", 1);
      write(fd2, "B", 1);
      close(fd2);
    }
    close(fd);
    fd = open("pt_dup", O_RDONLY);
    char b[4];
    int n = (fd >= 0) ? read(fd, b, 2) : -1;
    if (fd >= 0)
      close(fd);
    if (n == 2 && b[0] == 'A' && b[1] == 'B')
      ok6 = 1;
    unlink("pt_dup");
  }
  check(ok6, "FS: dup() shares file offset");

  // 7. chdir() trong tien trinh con
  int ok7 = 0;
  if (mkdir("pt_sub") == 0) {
    int pid = fork();
    if (pid == 0) {
      if (chdir("pt_sub") == 0) {
        int cfd = open("inside", O_CREATE | O_RDWR);
        if (cfd >= 0)
          close(cfd);
        exit(0);
      }
      exit(1);
    }
    int status = -1;
    wait(&status);
    struct stat st;
    if (status == 0 && stat("pt_sub/inside", &st) == 0)
      ok7 = 1;
    unlink("pt_sub/inside");
    unlink("pt_sub");
  }
  check(ok7, "FS: chdir() creates file in target directory");

  // 8. Xu ly loi fd va duong dan khong hop le
  char tmp[8];
  int ok8 = (open("pt_nonexistent_xyz", O_RDONLY) < 0) &&
            (read(-1, tmp, 4) < 0) && (write(999, "x", 1) < 0) &&
            (close(999) < 0);
  check(ok8, "FS: reject invalid fd and nonexistent path");
}

// --- Nhom 2: Tien trinh, Pipe va Bo nho ---

static void
test_proc_mem_suite(void)
{
  // 9. fork() va wait() tra ve dung ma thoat
  int pid = fork();
  if (pid == 0)
    exit(42);
  int st = 0;
  int wpid = wait(&st);
  check(wpid == pid && st == 42, "Proc: fork() and wait() exit status");

  // 10. getpid() luon duong va khac nhau giua cha va con
  int p_parent = getpid();
  int fds[2];
  int ok10 = 0;
  if (pipe(fds) == 0) {
    pid = fork();
    if (pid == 0) {
      int p_child = getpid();
      close(fds[0]);
      write(fds[1], &p_child, sizeof(p_child));
      close(fds[1]);
      exit(0);
    }
    close(fds[1]);
    int p_child = -1;
    read(fds[0], &p_child, sizeof(p_child));
    close(fds[0]);
    wait(0);
    ok10 = (p_parent > 0 && p_child > 0 && p_parent != p_child);
  }
  check(ok10, "Proc: getpid() unique across parent and child");

  // 11. Pipe truyen du lieu nhieu byte
  int ok11 = 0;
  if (pipe(fds) == 0) {
    pid = fork();
    if (pid == 0) {
      close(fds[0]);
      for (int i = 0; i < 64; i++)
        write(fds[1], "01234567", 8);
      close(fds[1]);
      exit(0);
    }
    close(fds[1]);
    char rbuf[64];
    int total = 0, n;
    while ((n = read(fds[0], rbuf, sizeof(rbuf))) > 0)
      total += n;
    close(fds[0]);
    wait(0);
    ok11 = (total == 512);
  }
  check(ok11, "IPC: pipe transfers 512 bytes cleanly");

  // 12. Pipe EOF khi dau ghi dong
  int ok12 = 0;
  if (pipe(fds) == 0) {
    close(fds[1]);
    char c;
    int n = read(fds[0], &c, 1);
    close(fds[0]);
    ok12 = (n == 0);
  }
  check(ok12, "IPC: pipe returns EOF when write end closed");

  // 13. kill() ngat tien trinh con dang pause
  int ok13 = 0;
  pid = fork();
  if (pid == 0) {
    pause(200);
    exit(0);
  }
  if (pid > 0) {
    pause(2);
    if (kill(pid) == 0) {
      int w = wait(0);
      ok13 = (w == pid);
    }
  }
  check(ok13, "Proc: kill() terminates sleeping child");

  // 14. sbrk() cap phat va thu hoi bo nho trong tien trinh con
  pid = fork();
  if (pid == 0) {
    char *p = sbrk(8192);
    if (p == (char *)-1)
      exit(1);
    p[0] = 'X';
    p[4096] = 'Y';
    if (p[0] != 'X' || p[4096] != 'Y')
      exit(2);
    if (sbrk(-8192) == (char *)-1)
      exit(3);
    exit(0);
  }
  st = -1;
  wait(&st);
  check(st == 0, "Mem: sbrk() allocate, access, and shrink");

  // 15. malloc() va free() nhieu vong lap trong tien trinh con
  pid = fork();
  if (pid == 0) {
    for (int i = 0; i < 30; i++) {
      char *m = malloc(1024);
      if (m == 0)
        exit(1);
      memset(m, i, 1024);
      free(m);
    }
    exit(0);
  }
  st = -1;
  wait(&st);
  check(st == 0, "Mem: malloc() and free() repeated cycles");

  // 16. exec() chay lenh echo trong tien trinh con
  int ok16 = 0;
  if (pipe(fds) == 0) {
    pid = fork();
    if (pid == 0) {
      close(1);
      dup(fds[1]);
      close(fds[0]);
      close(fds[1]);
      char *argv[] = {"echo", "hello_exec", 0};
      exec("echo", argv);
      exit(1);
    }
    close(fds[1]);
    char ebuf[32];
    int n = read(fds[0], ebuf, sizeof(ebuf) - 1);
    close(fds[0]);
    wait(&st);
    if (n > 0) {
      ebuf[n] = '\0';
      ok16 = (st == 0 && contains_str(ebuf, "hello_exec"));
    }
  }
  check(ok16, "Proc: exec() runs echo with pipe redirection");
}

// --- Nhom 3: ProcFS va cac tinh nang he thong ---

static void
test_procfs_suite(void)
{
  char buf[512];
  char path[64];
  int mypid = getpid();

  // 17. Duyet /proc co cac muc co ban
  int fd = open("/proc", O_RDONLY);
  int ok17 = 0;
  if (fd >= 0) {
    struct dirent de;
    int has_up = 0, has_mem = 0, has_procs = 0, has_1 = 0;
    while (read(fd, &de, sizeof(de)) == sizeof(de)) {
      if (strcmp(de.name, "uptime") == 0)
        has_up = 1;
      else if (strcmp(de.name, "meminfo") == 0)
        has_mem = 1;
      else if (strcmp(de.name, "processes") == 0)
        has_procs = 1;
      else if (strcmp(de.name, "1") == 0)
        has_1 = 1;
    }
    close(fd);
    ok17 = (has_up && has_mem && has_procs && has_1);
  }
  check(ok17, "ProcFS: /proc readdir contains core entries");

  // 18. Doc /proc/uptime va kiem tra gia tri hop le
  fd = open("/proc/uptime", O_RDONLY);
  int ok18 = 0;
  if (fd >= 0) {
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n > 0) {
      buf[n] = '\0';
      ok18 = (atoi(buf) >= 0);
    }
  }
  check(ok18, "ProcFS: /proc/uptime readable and non-negative");

  // 19. Doc /proc/meminfo co du 4 truong thong tin
  fd = open("/proc/meminfo", O_RDONLY);
  int ok19 = 0;
  if (fd >= 0) {
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n > 0) {
      buf[n] = '\0';
      ok19 = contains_str(buf, "MemTotal:") && contains_str(buf, "MemFree:") &&
             contains_str(buf, "FreePages:") &&
             contains_str(buf, "FreeInodes:");
    }
  }
  check(ok19, "ProcFS: /proc/meminfo reports pages and inodes");

  // 20. Doc /proc/processes
  fd = open("/proc/processes", O_RDONLY);
  int ok20 = 0;
  if (fd >= 0) {
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n > 0) {
      buf[n] = '\0';
      ok20 = contains_str(buf, "init") || contains_str(buf, "projecttests");
    }
  }
  check(ok20, "ProcFS: /proc/processes lists active processes");

  // 21. Doc /proc/<pid>/status cua tien trinh hien tai
  build_proc_path(path, mypid, "/status");
  fd = open(path, O_RDONLY);
  int ok21 = 0;
  if (fd >= 0) {
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    ok21 = (n > 0);
  }
  check(ok21, "ProcFS: /proc/<pid>/status readable");

  // 22. Doc /proc/<pid>/maps va kiem tra quyen r-xp / rw-p
  build_proc_path(path, mypid, "/maps");
  fd = open(path, O_RDONLY);
  int ok22 = 0;
  if (fd >= 0) {
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n > 0) {
      buf[n] = '\0';
      ok22 = contains_str(buf, "r-xp") && contains_str(buf, "rw-p");
    }
  }
  check(ok22, "ProcFS: /proc/<pid>/maps shows Sv39 permissions");

  // 23. /proc/<pid>/maps cap nhat sau sbrk() trong tien trinh con
  int pid = fork();
  if (pid == 0) {
    char cpath[64];
    char b1[256], b2[256];
    build_proc_path(cpath, getpid(), "/maps");
    int cfd = open(cpath, O_RDONLY);
    if (cfd < 0)
      exit(1);
    int n1 = read(cfd, b1, sizeof(b1) - 1);
    close(cfd);
    if (n1 <= 0)
      exit(1);
    b1[n1] = '\0';

    if (sbrk(8192) == (char *)-1)
      exit(1);
    cfd = open(cpath, O_RDONLY);
    if (cfd < 0)
      exit(1);
    int n2 = read(cfd, b2, sizeof(b2) - 1);
    close(cfd);
    if (n2 <= 0)
      exit(1);
    b2[n2] = '\0';

    exit(strcmp(b1, b2) == 0 ? 1 : 0);
  }
  int st = -1;
  wait(&st);
  check(st == 0, "ProcFS: /proc/<pid>/maps updates after sbrk()");

  // 24. Doc /proc/<pid>/nice
  build_proc_path(path, mypid, "/nice");
  fd = open(path, O_RDONLY);
  int ok24 = 0;
  if (fd >= 0) {
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    ok24 = (n > 0);
  }
  check(ok24, "ProcFS: /proc/<pid>/nice readable");

  // 25. Doc tung byte nho (small buffer) tu /proc/meminfo
  fd = open("/proc/meminfo", O_RDONLY);
  int ok25 = 0;
  if (fd >= 0) {
    char c;
    int cnt = 0;
    while (read(fd, &c, 1) == 1)
      cnt++;
    close(fd);
    ok25 = (cnt > 10);
  }
  check(ok25, "ProcFS: small 1-byte reads with offset work");

  // 26. Bao ve read-only: khong cho tao file, ghi, mkdir, unlink trong /proc
  int ok26 = 1;
  if (open("/proc/newfile", O_CREATE | O_RDWR) >= 0)
    ok26 = 0;
  if (mkdir("/proc/newdir") >= 0)
    ok26 = 0;
  if (unlink("/proc/meminfo") >= 0)
    ok26 = 0;
  fd = open("/proc/meminfo", O_RDONLY);
  if (fd >= 0) {
    if (write(fd, "abc", 3) >= 0)
      ok26 = 0;
    close(fd);
  }
  check(ok26, "ProcFS: read-only protection blocks mutations");

  // 27. Tu choi PID khong ton tai va duong dan vuot cap
  int ok27 = (open("/proc/99999/maps", O_RDONLY) < 0) &&
             (open("/proc/99999/status", O_RDONLY) < 0) &&
             (open("/proc/99999/nice", O_RDONLY) < 0) &&
             (open("/proc/1/status/extra", O_RDONLY) < 0);
  check(ok27, "ProcFS: reject invalid PID and deep paths");

  // 28. Kiem tra uptime() syscall tang dan theo thoi gian
  int t1 = uptime();
  pause(2);
  int t2 = uptime();
  check(t2 >= t1, "Sys: uptime() advances monotonically");

  // 29. Ghi va doc /proc/<pid>/nice + tu choi gia tri ngoai bien (-20..19)
  int ok29 = 0;
  build_proc_path(path, mypid, "/nice");
  fd = open(path, O_WRONLY | O_CREATE | O_TRUNC);
  if (fd >= 0) {
    if (write(fd, "-12\n", 4) == 4)
      ok29 = 1;
    close(fd);
  }
  fd = open(path, O_RDONLY);
  if (fd >= 0) {
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n > 0) {
      buf[n] = '\0';
      ok29 = ok29 && contains_str(buf, "-12");
    } else {
      ok29 = 0;
    }
  } else {
    ok29 = 0;
  }
  fd = open(path, O_WRONLY);
  if (fd >= 0) {
    if (write(fd, "25\n", 3) >= 0 || write(fd, "-25\n", 4) >= 0 ||
        write(fd, "bad\n", 4) >= 0)
      ok29 = 0;
    close(fd);
  }
  fd = open(path, O_WRONLY);
  if (fd >= 0) {
    write(fd, "0\n", 2);
    close(fd);
  }
  check(ok29, "ProcFS: writable /proc/<pid>/nice validates range (-20..19)");

  // 30. Kiem tra truong Rtime va CpuTime trong /proc/<pid>/status tang khi chay CPU
  build_proc_path(path, mypid, "/status");
  int rt0 = -1, rt1 = -1;
  fd = open(path, O_RDONLY);
  if (fd >= 0) {
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n > 0) {
      buf[n] = '\0';
      rt0 = parse_meminfo_val(buf, "Rtime:\t");
    }
  }
  volatile uint64 burn = 0;
  int start_t = uptime();
  while (uptime() - start_t < 5)
    burn++;
  (void)burn;
  fd = open(path, O_RDONLY);
  if (fd >= 0) {
    int n = read(fd, buf, sizeof(buf) - 1);
    close(fd);
    if (n > 0) {
      buf[n] = '\0';
      rt1 = parse_meminfo_val(buf, "Rtime:\t");
    }
  }
  check(rt0 >= 0 && rt1 > rt0, "ProcFS: Rtime in status advances under load");

  // 31. Chay ps va top trong tien trinh con va kiem tra ket qua
  int ok31 = 0;
  char cmd_out[1024];
  int pfd[2];
  if (pipe(pfd) == 0) {
    int cpid = fork();
    if (cpid == 0) {
      close(pfd[0]);
      close(1);
      dup(pfd[1]);
      close(pfd[1]);
      char *argv[] = {"ps", 0};
      exec("ps", argv);
      exit(1);
    }
    close(pfd[1]);
    int tot = 0;
    while (tot < (int)sizeof(cmd_out) - 1) {
      int n = read(pfd[0], cmd_out + tot, sizeof(cmd_out) - 1 - tot);
      if (n <= 0)
        break;
      tot += n;
    }
    cmd_out[tot] = '\0';
    close(pfd[0]);
    int wst = -1;
    wait(&wst);
    if (wst == 0 && tot > 0) {
      ok31 = contains_str(cmd_out, "PID") && contains_str(cmd_out, "init");
    }
  }
  if (ok31 && pipe(pfd) == 0) {
    int cpid = fork();
    if (cpid == 0) {
      close(pfd[0]);
      close(1);
      dup(pfd[1]);
      close(pfd[1]);
      char *argv[] = {"top", "1", "10", 0};
      exec("top", argv);
      exit(1);
    }
    close(pfd[1]);
    int tot = 0;
    while (tot < (int)sizeof(cmd_out) - 1) {
      int n = read(pfd[0], cmd_out + tot, sizeof(cmd_out) - 1 - tot);
      if (n <= 0)
        break;
      tot += n;
    }
    cmd_out[tot] = '\0';
    close(pfd[0]);
    int wst = -1;
    wait(&wst);
    if (wst == 0 && tot > 0) {
      ok31 = contains_str(cmd_out, "XV6 TOP") &&
             contains_str(cmd_out, "MemFree:") &&
             contains_str(cmd_out, "CPU total:");
    } else {
      ok31 = 0;
    }
  } else {
    ok31 = 0;
  }
  check(ok31, "Tools: ps and top execute cleanly via /proc");

  // 32. Kiem tra an toan tai su dung slot PID khi fd van mo
  int ok32 = 0;
  int gfd[2];
  if (pipe(gfd) == 0) {
    int cpid = fork();
    if (cpid == 0) {
      close(gfd[1]);
      char ch;
      read(gfd[0], &ch, 1);
      close(gfd[0]);
      exit(0);
    }
    if (cpid > 0) {
      close(gfd[0]);
      build_proc_path(path, cpid, "/status");
      int sfd = open(path, O_RDONLY);
      build_proc_path(path, cpid, "/maps");
      int mfd = open(path, O_RDONLY);
      write(gfd[1], "x", 1);
      close(gfd[1]);
      wait(0);

      int gfd2[2];
      if (pipe(gfd2) == 0) {
        int npid = fork();
        if (npid == 0) {
          close(gfd2[1]);
          char ch;
          read(gfd2[0], &ch, 1);
          close(gfd2[0]);
          exit(0);
        }
        if (npid > 0) {
          close(gfd2[0]);
          char tbuf[32];
          int rs = (sfd >= 0) ? read(sfd, tbuf, sizeof(tbuf)) : -1;
          int rm = (mfd >= 0) ? read(mfd, tbuf, sizeof(tbuf)) : -1;
          ok32 = (sfd >= 0 && mfd >= 0 && rs == 0 && rm == 0);
          write(gfd2[1], "y", 1);
          close(gfd2[1]);
          wait(0);
        }
      }
      if (sfd >= 0)
        close(sfd);
      if (mfd >= 0)
        close(mfd);
    }
  }
  check(ok32, "ProcFS: stale fd returns EOF after process exit & slot reuse");

  // 33. Stress dong thoi fork/exec/sbrk/exit trong khi doc /proc/<pid>/status & maps
  int ok33 = 1;
  int workers[2];
  for (int w = 0; w < 2; w++) {
    int wpid = fork();
    if (wpid < 0) {
      ok33 = 0;
      workers[w] = -1;
      break;
    }
    if (wpid == 0) {
      for (int i = 0; i < 15; i++) {
        int spid = fork();
        if (spid == 0) {
          sbrk(4096);
          char *argv[] = {"echo", "ok", 0};
          int sink[2];
          if (pipe(sink) == 0) {
            close(1);
            dup(sink[1]);
            close(sink[0]);
            close(sink[1]);
          }
          exec("echo", argv);
          exit(1);
        } else if (spid > 0) {
          wait(0);
        }
      }
      exit(0);
    }
    workers[w] = wpid;
  }
  for (int pass = 0; pass < 12 && ok33; pass++) {
    int dfd = open("/proc", O_RDONLY);
    if (dfd < 0) {
      ok33 = 0;
      break;
    }
    struct dirent de;
    while (read(dfd, &de, sizeof(de)) == sizeof(de)) {
      if (de.inum == 0)
        continue;
      char dname[DIRSIZ + 1];
      memmove(dname, de.name, DIRSIZ);
      dname[DIRSIZ] = '\0';
      if (dname[0] >= '1' && dname[0] <= '9') {
        int dp = atoi(dname);
        build_proc_path(path, dp, "/maps");
        int mf = open(path, O_RDONLY);
        if (mf >= 0) {
          read(mf, buf, sizeof(buf) - 1);
          close(mf);
        }
        build_proc_path(path, dp, "/status");
        int sf = open(path, O_RDONLY);
        if (sf >= 0) {
          read(sf, buf, sizeof(buf) - 1);
          close(sf);
        }
      }
    }
    close(dfd);
  }
  for (int w = 0; w < 2; w++) {
    if (workers[w] > 0) {
      int wst = -1;
      if (wait(&wst) < 0 || wst != 0)
        ok33 = 0;
    }
  }
  check(ok33,
        "ProcFS: concurrent fork/exec/sbrk/exit with maps & status reads");

  // 34. Tu choi PID tran so 32-bit, leading zero va chuan hoa '.' / '..'
  int ok34 = (open("/proc/4294967297/status", O_RDONLY) < 0) &&
             (open("/proc/2147483648/status", O_RDONLY) < 0) &&
             (open("/proc/01/status", O_RDONLY) < 0) &&
             (open("/proc/1/status/..", O_RDONLY) < 0);
  int df1 = open("/proc/./1/nice", O_RDONLY);
  int df2 = open("/proc/1/../uptime", O_RDONLY);
  int df3 = open("/proc/../README", O_RDONLY);
  if (df1 < 0 || df2 < 0 || df3 < 0)
    ok34 = 0;
  if (df1 >= 0)
    close(df1);
  if (df2 >= 0)
    close(df2);
  if (df3 >= 0)
    close(df3);
  check(ok34, "ProcFS: reject PID overflow/leading-0 and normalize ./..");
}

int
main(int argc, char *argv[])
{
  int pages_before = 0, inodes_before = 0;
  int pages_after = 0, inodes_after = 0;

  printf("========================================\n");
  printf("Running projecttests (>= 25 test cases)\n");
  printf("========================================\n");

  if (read_resource_snapshot(&pages_before, &inodes_before) < 0) {
    printf("[FAIL] Cannot read initial /proc/meminfo snapshot\n");
    exit(1);
  }
  printf("[INFO] Before tests -> free-pages: %d, free-inodes: %d\n",
         pages_before, inodes_before);

  test_fs_suite();
  test_proc_mem_suite();
  test_procfs_suite();

  if (read_resource_snapshot(&pages_after, &inodes_after) < 0) {
    printf("[FAIL] Cannot read final /proc/meminfo snapshot\n");
    exit(1);
  }
  printf("[INFO] After tests  -> free-pages: %d, free-inodes: %d\n",
         pages_after, inodes_after);

  check(pages_before == pages_after, "Leak check: free-pages unchanged");
  check(inodes_before == inodes_after, "Leak check: free-inodes unchanged");

  printf("========================================\n");
  printf("Summary: %d/%d PASSED, %d FAILED\n", passed_tests, total_tests,
         failed_tests);
  printf("========================================\n");

  if (failed_tests > 0)
    exit(1);
  exit(0);
}