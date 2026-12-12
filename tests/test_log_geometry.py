#!/usr/bin/env python3
# SPDX-License-Identifier: EUPL-1.2
"""Native printk geometry and bootstrap wrap across the full T27 domain."""
import unittest
from test_math54 import WideGuest, R, M


class LogGeometry(WideGuest):
    header = 'k3_log'
    sources = ['log_geometry.c']

    def test_config_and_boot_override(self):
        code = 'int main(void){unsigned long n;'
        for shift in range(12,26):
            order = next(k for k in range(27) if 3**k >= 2**shift)
            code += f'if(K3_LOG_ORDER({shift})!={order})return -1;'
            code += f'if(K3_LOG_SIZE(K3_LOG_ORDER({shift}))!={3**order}UL)return -2;'
            code += f'if(k3_log_order({3**order}UL)!={order})return -3;'
        for arg,value in [('0',0),('27',27),('010',8),('0x2A',42),('128K',131072),
                          ('1m',1024**2),('2G',2**31),('9E',2**31+1),
                          ('9999999999999999999999999999',2**31+1)]:
            cap = 0 if not value else next(3**k for k in range(27) if 3**k>=min(value,2**31))
            code += f'if(!k3_log_parse_size("{arg}",&n) || n!={value}UL)return -4;'
            code += f'if(k3_log_capacity(n)!={cap}UL)return -5;'
        for arg in ['', '08', '0x','-1','3KB','no']:
            code += f'n=42;if(k3_log_parse_size("{arg}",&n) || n!=42)return -6;'
        self.execute(code+'return 42;}')

    def test_ids_states_and_data_wrap(self):
        radix = 3**25
        code = 'int main(void){unsigned long id,state,pos,size;'
        for value in [0,1,radix-1,radix,M,M+1,R-1]:
            code += f'id=K3_LOG_ID({value}UL);if(id!={value%radix}UL)return -1;'
            for state in range(4):
                word = state*radix + value%radix
                code += f'state=K3_LOG_PACK(id,{state});if(state!={word}UL)return -2;'
                code += f'if(K3_LOG_ID(state)!=id || K3_LOG_STATE(state)!={state})return -3;'
        for order in [8,11,20]:
            size=3**order
            code += f'size=K3_LOG_SIZE({order});'
            for pos in [size-3,size,M+1,R-size,R-3,R-2,R-1]:
                code += f'pos={pos}UL;if(K3_LOG_INDEX(pos,size)!={pos%size}UL)return -4;'
                code += f'if(K3_LOG_WRAPS(pos,size)!={pos//size}UL)return -5;'
                code += f'if(K3_LOG_WRAP_START(pos,size)!={pos-pos%size}UL)return -6;'
                code += f'if(K3_LOG_DATALESS(pos)!={pos%3})return -7;'
            count=size//27
            code += f'id=K3_LOG_ID(0UL-({count}UL+1));if(id!={radix-count-1}UL)return -8;'
            code += f'if(K3_LOG_INDEX(id+1,{count}UL)!=0)return -9;'
        self.execute(code+'return 42;}')

    def test_invalid_order_traps(self):
        for n in (0,28):
            self.execute(f'int main(void){{return k3_log_order({n});}}',False)


if __name__ == '__main__':
    unittest.main(verbosity=2)
