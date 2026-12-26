/*                        Copyright (c) 1989 Bellcore
 *                            All Rights Reserved
 *       Permission is granted to copy or use this program, EXCEPT that it
 *       may not be sold for profit, the copyright notice must be reproduced
 *       on copies, and credit should be given to Bellcore where it is due.
 *       BELLCORE MAKES NO WARRANTY AND ACCEPTS NO LIABILITY FOR THIS PROGRAM.
 */


	if (wide<0) {
		
		x_dst += wide;
		wide = - wide;
		}

	if (count<0) {
		y_dst += count;
		count = - count;
		
		}

	/* clip destination */

   if (x_dst < 0) {
		
		if (src_map)
			x_src -= x_dst;
		wide += x_dst;
		x_dst = 0;
		}

   if (y_dst < 0) {
		
		if (src_map)
			y_src -= y_dst;
		count += y_dst;
		y_dst = 0;
		}

	/* clip source */

	if (src_map) {
		if (x_src < 0) {
			
			x_dst -= x_src;
			wide += x_src;
			x_src = 0;
			}

		if (y_src < 0) {
			
			y_dst-=y_src;
			count+=y_src;
			y_src=0;
			}
			
		if ((i = x_src+wide - src_map->wide) > 0) {
			
			wide -= i;
			}

		if ((i = y_src+count - src_map->high) > 0) {
			
			count -= i;
			}
		}

	if ((i = x_dst + wide - dst_map->wide) > 0) {
		
		wide -= i;
		}
	if ((i = y_dst + count - dst_map->high) > 0) {
		
		count -= i;
		}

	if (wide<1 || count < 1) {
		
		return;
		}

	lmask = GETLSB(UINT32_MAX, (x_dst&31));
	rmask = GETMSB(UINT32_MAX, (31 - ((x_dst+wide-1)&31)));
	