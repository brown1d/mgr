#pragma once
// Load system declarations before the legacy P_ALL and cursor macros.
#include <stdlib.h>
#include <string.h>
#include <sys/wait.h>
#include <unistd.h>
#include <mgr/mgr.h>
#include <mgr/hfont.h>

int m_bitc_sendh(int w, int h, int depth, int to, int x, int y, int temporary);
int m_bitc_sendb(char *data, size_t length);
int m_bitc_sent(void);
