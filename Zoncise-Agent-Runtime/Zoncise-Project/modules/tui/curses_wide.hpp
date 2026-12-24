#pragma once

/*
========================================================
    Created by deepseek-v4.1-flash (AI) at 23/12/2026.
    这是 curses 宽字符头文件选择封装，包含：

    选择 ncursesw / ncurses 头文件

========================================================
*/


//============ include-(START) ============

//--------工具区--------
#if __has_include(<ncursesw/curses.h>)
#include <ncursesw/curses.h>           // 宽字符 ncurses
#elif __has_include(<ncurses.h>)
#include <ncurses.h>                   // 宽字符 ncurses
#else
#include <curses.h>                    // ncurses
#endif

//============ include-(END) ============
