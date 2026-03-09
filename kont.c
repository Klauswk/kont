#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <sys/mount.h>
#include <fcntl.h>
#include <linux/sched.h>    /* Definition of struct clone_args */
#include <sys/utsname.h>
#include <sched.h>          /* Definition of CLONE_* constants */
#include <sys/syscall.h>    /* Definition of SYS_* constants */
#include <unistd.h>
#include <sys/wait.h>
#include <string.h>
#include <assert.h>
#include <limits.h>
#include <errno.h>

#define STACK_SIZE 4096
#define MAP_BUF_SIZE 100

void* stack[STACK_SIZE*STACK_SIZE] = {0};

static void update_map(char *mapping, char *map_file)
{
  int fd;
  size_t map_len;     /* Length of 'mapping' */

  /* Replace commas in mapping string with newlines.  */

  map_len = strlen(mapping);
  for (size_t j = 0; j < map_len; j++)
    if (mapping[j] == ',')
      mapping[j] = '\n';

  fd = open(map_file, O_RDWR);
  if (fd == -1) {
    fprintf(stderr, "ERROR: open %s: %s\n", map_file,
        strerror(errno));
    exit(EXIT_FAILURE);
  }

  if (write(fd, mapping, map_len) != map_len) {
    fprintf(stderr, "ERROR: write %s: %s\n", map_file,
        strerror(errno));
    exit(EXIT_FAILURE);
  }

  close(fd);
}

 static void proc_setgroups_write(pid_t child_pid, char *str)
 {
  char setgroups_path[PATH_MAX];
  int fd;

  snprintf(setgroups_path, PATH_MAX, "/proc/%jd/setgroups",
      (intmax_t) child_pid);

  fd = open(setgroups_path, O_RDWR);
  if (fd == -1) {

    if (errno != ENOENT)
      fprintf(stderr, "ERROR: open %s: %s\n", setgroups_path,
          strerror(errno));
    return;
  }

  if (write(fd, str, strlen(str)) == -1)
    fprintf(stderr, "ERROR: write %s: %s\n", setgroups_path,
        strerror(errno));

  close(fd);
}

int child(void *arg)
{
  struct utsname uts;
  int* fd = arg;
  char ch;

  /* Change hostname in UTS namespace of child.  */
  close(fd[1]);
  if (read(fd[0], &ch, 1) != 0) {
    fprintf(stderr,
        "Failure in child: read from pipe returned != 0\n");
    exit(EXIT_FAILURE);
  }

  close(fd[0]);

  if (sethostname("test", strlen("test")) == -1)
    assert(0 && "Couldn't change the hostname");

  char* args[] = {"sh"};

  printf("User: %d, GID: %d\n", getuid(), getgid());
  
  int chroot_result = chroot("/home/ubuntu/kont-images/alpine");

  if (chroot_result < 0) {
     printf("Something went wrong when changing root: %s\n", strerror(errno));
     return 1;
  }

  int chdir_result = chdir("/");

  if (chdir_result < 0) {
     printf("Something went wrong when changing directory: %s\n", strerror(errno));
     return 1;
  }

  int mount_result = mount("proc", 
      "proc",
      "proc",
      0,
      "");

  if (mount_result < 0) {
     printf("Something went wrong when mounting proc: %s\n", strerror(errno));
     return 1;
  }

  execv("/bin/sh", args);

  return 0;
}


int main(int argc, char **args)
{
  char map_buf[MAP_BUF_SIZE] = {0};
  char map_path[PATH_MAX] = {0};
  int fd[2];

  /* Change hostname in UTS namespace of child.  */
  for (int i = 0; i < argc; i++) printf("%s\n", args[i]);
       
  void* stackTop = stack + STACK_SIZE;  /* Assume stack grows downward */

  if (pipe(fd) < 0) return 1;
        
  pid_t pid = clone(child, stackTop, CLONE_NEWUSER | CLONE_NEWUTS | CLONE_NEWNS | CLONE_NEWPID | SIGCHLD, fd);
  if (pid == -1)
    assert(0 && "clone has failed");

  // USER ID
  snprintf(map_path, PATH_MAX, "/proc/%d/uid_map", pid);
  snprintf(map_buf, MAP_BUF_SIZE, "0 %d 1", getuid());
  update_map(map_buf, map_path);

  printf("uid: proc number: %s\n", map_path);
  printf("uid: map proc: %s\n", map_buf);
  //END HERE

  //GROUP ID
  proc_setgroups_write(pid, "deny");
  snprintf(map_path, PATH_MAX, "/proc/%d/gid_map", pid);
  snprintf(map_buf, MAP_BUF_SIZE, "0 %d 1", getgid());
  update_map(map_buf, map_path);

  printf("gid: proc number: %s\n", map_path);
  printf("gid: map proc: %s\n", map_buf);
  //END HERE

  close(fd[1]);

  if (waitpid(pid, NULL, 0) == -1)    /* Wait for child */
    assert(0 && "Failed when waiting for child");
  return 0;
}

