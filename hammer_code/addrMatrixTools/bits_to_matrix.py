banks = [
    #Bank
    (1 << 0xf) ^ 0x4440000,
    (1 << 0x10) ^ 0x8880000,
    #Bank Group
    (1 << 0x8) ^ 0x40800,
    (1 << 0xd) ^ 0x11110000,
    (1 << 0xe) ^ 0x22220000,
    #Rank

    #Channel
    0x130c3200,
]

rows =[
    #Row
    (1 << 0x11),
    (1 << 0x12),
    (1 << 0x13),
    (1 << 0x14),
    (1 << 0x15),
    (1 << 0x16),
    (1 << 0x17),
    (1 << 0x18),
    (1 << 0x19),
    (1 << 0x1a),
    (1 << 0x1b),
    (1 << 0x1c),
]

cols = [
    #Col
    (1 << 0x0),
    (1 << 0x1),
    (1 << 0x2),
    (1 << 0x3),
    (1 << 0x4),
    (1 << 0x5),
    (1 << 0x7),
    (1 << 0x6),
    (1 << 0x9),
    (1 << 0xa),
    (1 << 0xb),
    (1 << 0xc),
]

print("Bank: " + str(len(banks)) + " Rows: " + str(len(rows)) + " Cols: " + str(len(cols)))

for i in range(len(banks)):
    print(format(banks[i], "#032b")+ ",")

for i in range(len(cols)-1, -1, -1):
    print(format(cols[i], "#032b")+ ",")
for i in range(len(rows)-1, -1, -1):
    print(format(rows[i], "#032b")+ ",")

