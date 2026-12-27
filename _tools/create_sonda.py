import os

# This script writes the clean sonda.c standalone binary
# Read the template from the tmp-sonda files and combine them

# We'll write the full sonda.c directly
path = 'C:/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron_sonda/sonda.c'

# Use the existing tmp-sonda-p1..p5 content but adapt for standalone
# Read the tmp files
parts = []
for i in range(1, 6):
    p = f'C:/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-sonda-p{i}.txt'
    with open(p, 'r') as f:
        parts.append(f.read())

combined = ''.join(parts)

# Now write a clean standalone version by replacing the embedded-specific parts
# and adding main()

# The combined content is for embedding in girotron_desktop.c
# We need to create a standalone version

# Let's write it directly using the same content as the tmp files but with:
# 1. Proper includes and constants at top
# 2. main() function at end
# 3. sonda_publish that prints to stdout instead of using window/slot
# 4. clipboard writing via temp file + rename

with open(path, 'w') as f:
    f.write(combined)

print('Combined tmp-sonda written to sonda.c')
