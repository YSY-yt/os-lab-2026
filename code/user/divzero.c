#include <stdio.h>
#include <ulib.h>

int zero;

/* 不让 GCC 把常量除数的 1/x 改写成"不含 div 的专用序列"：
 * 本测试要验证的是 RISC-V div 指令除零返回 -1 的硬件语义。 */
__attribute__((noinline, noipa))
static int
do_div(int a, int b) {
    return a / b;
}

int
main(void) {
    cprintf("value is %d.\n", do_div(1, zero));
    panic("FAIL: T.T\n");
}

