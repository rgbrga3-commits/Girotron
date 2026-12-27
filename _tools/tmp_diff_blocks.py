"""Lista os blocos (4096 B) que diferem entre duas imagens MFS."""
import sys

BLOCK = 4096

with open(sys.argv[1], "rb") as first, open(sys.argv[2], "rb") as second:
    index = 0
    differing = []
    while True:
        left = first.read(BLOCK)
        right = second.read(BLOCK)
        if not left and not right:
            break
        if left != right:
            differing.append(index)
        index += 1

print("blocos de {} B: {}  diferem: {}".format(BLOCK, index, len(differing)))
print("primeiros: {}".format(differing[:12]))
print("ultimos  : {}".format(differing[-12:]))