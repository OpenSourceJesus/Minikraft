#!/usr/bin/env python3
import re

file_path = 'unikraft-echo-server/.unikraft/build/liblwip/origin/fork-lwip-UNIKRAFT-2_1_x/src/include/lwip/sockets.h'

with open(file_path, 'r') as f:
    lines = f.readlines()

# Remove struct linger block (lines 254-261, 0-indexed: 253-260)
output_lines = lines[:254] + lines[262:]

# Guard SO flags: SO_NO_CHECK, SO_TYPE, SO_ERROR
for i in range(len(output_lines)):
    line = output_lines[i]
    if line.strip().startswith('#define SO_NO_CHECK') and '0x100a' in line:
        output_lines[i] = '#ifndef SO_NO_CHECK\n' + line + '#endif\n'
    elif line.strip().startswith('#define SO_TYPE') and '0x1008' in line:
        output_lines[i] = '#ifndef SO_TYPE\n' + line + '#endif\n'
    elif line.strip().startswith('#define SO_ERROR') and '0x1007' in line:
        output_lines[i] = '#ifndef SO_ERROR\n' + line + '#endif\n'

with open(file_path, 'w') as f:
    f.writelines(output_lines)

print('Fixed struct linger, SO_NO_CHECK, SO_TYPE, and SO_ERROR')
