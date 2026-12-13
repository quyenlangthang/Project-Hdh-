#include "types.h"
#include "param.h"
#include "riscv.h"
#include "spinlock.h"
#include "proc.h"
#include "defs.h"

const char *
procstate_name(enum procstate state)
{
  switch (state) {
  case UNUSED:
    return "unused";
  case USED:
    return "used";
  case SLEEPING:
    return "sleeping";
  case RUNNABLE:
    return "runnable";
  case RUNNING:
    return "running";
  case ZOMBIE:
    return "zombie";
  default:
    return "???";
  }
}
