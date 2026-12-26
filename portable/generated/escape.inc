/*{{{}}}*/
/*{{{  Notes*/
/*                        Copyright (c) 1987 Bellcore
 *                            All Rights Reserved
 *       Permission is granted to copy or use this program, EXCEPT that it
 *       may not be sold for profit, the copyright notice must be reproduced
 *       on copies, and credit should be given to Bellcore where it is due.
 *       BELLCORE MAKES NO WARRANTY AND ACCEPTS NO LIABILITY FOR THIS PROGRAM.
 */


case '0': case '1': case '2': case '3': case '4':
        case '5': case '6': case '7': case '8': case '9':
	      {
	      int n = W(esc)[W(esc_cnt)];

	      if(n > 999999 || n < -999999){ p->bad=true; break; }
 if(n >= 0)
		 n = n*10 + (c - '0');
	      else
		 n = n*10 - (c - '0');
              W(flags) |= W_ESCAPE;
              if (W(flags)&W_MINUS && n != 0) {
                 n = -n;
                 W(flags) &= ~(W_MINUS);
                 }
	      W(esc)[W(esc_cnt)] = n;
	      }
              break;
        /*}}}  */
        /*{{{  E_SEP1, E_SEP2 field seperators*/
        case E_SEP1:
        case E_SEP2:
              if (W(esc_cnt)+1 < MAXESC)
                  W(esc_cnt)++; else p->bad=true;
              W(esc)[W(esc_cnt)] = 0;
              W(flags) &= ~(W_MINUS);
              W(flags) |= W_ESCAPE;
              break;
        /*}}}  */
        /*{{{  E_MINUS      -- set the MINUS flag*/
        case E_MINUS:
              W(flags) |= (W_ESCAPE|W_MINUS);
              break;
        /*}}}  */
        /*{{{  E_NULL       -- do nothing*/
        