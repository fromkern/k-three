/* SPDX-License-Identifier: GPL-2.0-only */
/* Native T27 user probe, linked separately at its actual virtual address. */
int k3t_user_trap(int code, int value);
int main() {
    int *page=43046721;
    if (*page != 0) return k3t_user_trap(99,-1);
    *page=123;
    if (*page != 123) return k3t_user_trap(99,-2);
    if (k3t_user_trap(2,456)!=17 || *page!=456) return k3t_user_trap(99,-3);
    *page=123;
    k3t_user_trap(1,84);
    k3t_user_trap(1,50);
    k3t_user_trap(1,55);
    k3t_user_trap(1,10);
    return k3t_user_trap(0,42);
}
