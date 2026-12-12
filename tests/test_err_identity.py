#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native error pointers are disjoint from signed syscall results."""
import unittest
from test_math54 import WideGuest


class ErrorIdentity(WideGuest):
    header = 'k3_err'
    sources = ['err_identity.c']

    def test_domains_and_round_trip(self):
        self.execute('''
int calls;
void *once(void){calls++;return ERR_PTR(-17);}
int main(void){
 int n=1;
 while(n<=4095){
    void *p=ERR_PTR(-n);
    if(!IS_ERR(p) || !IS_ERR_VALUE(p) || !IS_ERR_OR_NULL(p))return -1;
    if(PTR_ERR(p)!=-n || PTR_ERR_OR_ZERO(ERR_CAST(p))!=-n)return -2;
    if(!IS_ERR_VALUE(-n) || IS_ERR_VALUE((void *)(-n)))return -3;
    n++;
 }
 if(!IS_ERR_VALUE(once()) || calls!=1)return -4;
 if(IS_ERR_VALUE(n++) || n!=4097)return -5;
 if(IS_ERR_VALUE(-4096) || IS_ERR_VALUE(0) || IS_ERR_VALUE(&n))return -6;
 if(ERR_PTR(0) || PTR_ERR(0) || IS_ERR(0) || !IS_ERR_OR_NULL(0))return -7;
 if(PTR_ERR_OR_ZERO(&n) || IS_ERR((void *)7625597484986UL))return -8;
 if(IS_ERR((char *)ERR_PTR(-1)-1) || IS_ERR((char *)ERR_PTR(-4095)+1))return -9;
 return 42;
}''')

    def test_invalid_inputs_trap(self):
        for op in ['ERR_PTR(1)','ERR_PTR(-4096)','PTR_ERR((void *)42)']:
            self.execute('int main(void){return (int)'+op+';}',False)


if __name__ == '__main__':
    unittest.main(verbosity=2)
