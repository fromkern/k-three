/* SPDX-License-Identifier: GPL-2.0-only */
/* Two instances share code but have independent ASIDs, data and C stacks.
 * Only exit invokes TRAP. Timer IRQs must preempt the computation itself. */
int k3t_user_trap(int code, int value);
int main() {
    int *page=43046721;
    int identity=page[0];
    if (identity<1 || identity>2 || page[1]!=0) return k3t_user_trap(99,-1);
    int sum=0;
    int i;
    for (i=0;i<1800;i++) {
        page[1]+=identity;
        sum+=i;
    }
    if (page[0]!=identity || page[1]!=1800*identity || sum!=1619100) return k3t_user_trap(99,-2);
    return k3t_user_trap(0,40+identity);
}
