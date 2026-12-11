/* A host stand-in for SysTick's COUNTFLAG, which a read of the CSR clears:
 * the volatile-read tests (bug_dead_trail_volatile_access,
 * bug_narrow_volatile_load_dead_local) observe through it that a load the
 * optimizer might drop really happened.  Off the board the "CSR" is a page
 * with no access: a read faults, the handler records it and opens the page,
 * and the load is retried.  The flag stays set until such a read. */
#ifndef HOST_COUNTFLAG_H
#define HOST_COUNTFLAG_H

#include <signal.h>
#include <string.h>
#include <sys/mman.h>

#define HOST_CSR_PAGE 4096
#define COUNTFLAG (1u << 16)

static volatile unsigned *host_csr_page;
static volatile sig_atomic_t host_csr_read;

static void host_csr_fault(int sig, siginfo_t *si, void *uc)
{
  char *a = (char *)si->si_addr, *p = (char *)host_csr_page;
  (void)uc;
  if (a < p || a >= p + HOST_CSR_PAGE)
  {
    signal(sig, SIG_DFL); /* a real fault: the retried access ends the run */
    return;
  }
  host_csr_read = 1;
  mprotect((void *)host_csr_page, HOST_CSR_PAGE, PROT_READ | PROT_WRITE);
}

static volatile unsigned *host_csr(void)
{
  if (!host_csr_page)
  {
    struct sigaction sa;
    host_csr_page = mmap(0, HOST_CSR_PAGE, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    *host_csr_page = COUNTFLAG;
    memset(&sa, 0, sizeof sa);
    sa.sa_sigaction = host_csr_fault;
    sa.sa_flags = SA_SIGINFO;
    sigaction(SIGSEGV, &sa, 0);
  }
  return host_csr_page;
}

#define SYST_CSR host_csr()

/* "Run SysTick until COUNTFLAG is set": close the page, forget past reads. */
static int arm_countflag(void)
{
  host_csr();
  host_csr_read = 0;
  mprotect((void *)host_csr_page, HOST_CSR_PAGE, PROT_NONE);
  return 1;
}

/* COUNTFLAG still set: no read of the CSR since arm_countflag. */
static int flag_left(void)
{
  return !host_csr_read;
}

#endif
