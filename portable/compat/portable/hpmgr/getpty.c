/*{{{}}}*/
/*{{{  #includes*/
#include <sys/types.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <sys/wait.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <termios.h>
#include <unistd.h>
/*}}}  */
/*{{{  #defines*/
/*
**	size of input and output buffers
*/
#define BFRSIZE		1024
#define SHELL		"/bin/sh"
/*}}}  */

/*{{{  function prototypes */
extern void cleanup();
extern int inmassage(char *, int);
extern int outmassage(char *, int);
int get_command(char **, int *);
/*}}}  */

/*{{{  variables*/
static char line[] = {"/dev/ptypX"};
extern char **environ;
int shellid;
int rem;
int verboseflag = 0;
#ifdef sun
#include <errno.h>
#endif

/*
** flags to signal that massage routines have more data ready to go
**	these flags are necessary so that massage routines can buffer
**	data if necessary
*/
int more_out = 0;
int more_in = 0;
/*}}}  */

/*{{{  mode*/
/* set terminal mode to: canonical, 0, or raw, 1. */
void mode(int f)
{
  struct termios term;
  static struct termios saved_term;

      tcgetattr(0, &term);
      switch (f) {
      case 0:
              /* restore canonical mode */
              tcsetattr(0, TCSAFLUSH, &saved_term);
              break;
      case 1:
              /* set terminal to raw mode */
              tcgetattr(0, &saved_term);
              term = saved_term;  
              term.c_lflag &= ~(ECHO|ICANON|IEXTEN|ISIG);
              term.c_iflag &= ~(BRKINT|ICRNL|INPCK|ISTRIP|IXON);
              term.c_cflag &= ~(CSIZE|PARENB);
              term.c_cflag |= CS8;
              term.c_oflag &= ~(OPOST);
              term.c_cc[VMIN] = 1;
              term.c_cc[VTIME] = 0;
              tcsetattr(0, TCSAFLUSH, &term);
              break;
      }
}
/*}}}  */
/*{{{  done*/
void
done()
{

	mode(0);
	if (shellid > 0 && kill(shellid, SIGKILL) >= 0)
		wait((int *)0);
	cleanup();
}
/*}}}  */
/*{{{  lostpeer*/
void
lostpeer()
{
	signal(SIGPIPE, SIG_IGN);
	fprintf(stderr,"\007Connection closed.\r\n");
	done();
}
/*}}}  */
/*{{{  getpty*/
int getpty(char **cmd)
{
	char pibuf[BFRSIZE], fibuf[BFRSIZE], *pbp, *fbp;
	int pcc = 0, fcc = 0;
	int cc;

	signal(SIGPIPE, lostpeer);
        shellid = get_command(cmd,&rem);
        if (shellid < 0 || rem < 0 || rem >= FD_SETSIZE) return(-1);

	signal(SIGINT, exit);
	signal(SIGHUP, exit);
	signal(SIGQUIT, exit);
	mode(1);
	signal(SIGINT, SIG_IGN);
	signal(SIGCHLD, done);
	for (;;)
	{
	fd_set ibits, obits;

		FD_ZERO(&ibits);
		FD_ZERO(&obits);

		if (fcc)
			FD_SET(rem, &obits);
		else
			FD_SET(0, &ibits);
		if (pcc >= 0)
			if (pcc)
				FD_SET(1, &obits);
			else
				FD_SET(rem, &ibits);
		if (fcc < 0 && pcc < 0)
			break;
		select(rem+1, &ibits, &obits, 0, 0);
		if ((fcc == 0) && more_in)
		{
			fbp = fibuf;
			fcc = inmassage(fibuf,-2);
		}
		else
		{
			if (FD_ISSET(0, &ibits)) {
				fcc = read(0, fibuf, sizeof (fibuf));
				if (fcc < 0 && errno == EWOULDBLOCK)
					fcc = 0;
				else {
					if (fcc <= 0)
						break;
					fbp = fibuf;
					fcc = inmassage(fibuf,fcc);
				}
			}
		}
		if ((pcc == 0) && more_out)
		{
			pbp = pibuf;
			pcc = outmassage(pibuf,-2);
		}
		else
		{
			if (FD_ISSET(rem, &ibits)) {
				pcc = read(rem, pibuf, sizeof (pibuf));
				pbp = pibuf;
				if (pcc < 0 && errno == EWOULDBLOCK)
					pcc = 0;
				else if (pcc <= 0)
					pcc = -1;
				pcc = outmassage(pibuf,pcc);
			}
		}
		if ((FD_ISSET(1, &obits)) && pcc > 0) {
			cc = write(1, pbp, pcc);
			if (cc > 0) {
				pcc -= cc;
				pbp += cc;
			}
		}
		if ((FD_ISSET(rem, &obits)) && fcc > 0) {
			cc = write(rem, fbp, fcc);
			if (cc > 0) {
				fcc -= cc;
				fbp += cc;
			}
		}
	}
	fprintf(stderr,"Closed connection.\r\n");
	done();
	/* this point should never be reached !!! */
	return(-2);
}
/*}}}  */

