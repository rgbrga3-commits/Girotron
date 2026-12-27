import io
p = r"C:\Users\Windows\Downloads\projetos\girotron-minix\minix\lib\libddekit\src\usb_client.c"
s = io.open(p, "r", encoding="utf-8", newline="").read()
i = s.find("submit mx_urb")
print(repr(s[i-20:i+260]))