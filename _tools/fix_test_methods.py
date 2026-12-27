from pathlib import Path

PROJECT = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix")
TEST_PATH = PROJECT / "_tools" / "tests" / "test_girotron_sonda.py"

with open(TEST_PATH, 'r', encoding='utf-8', errors='replace') as f:
    content = f.read()

# Add the missing helper methods to the test class
# Find the class definition and add methods after the existing helpers
class_pos = content.find('class GiroTronSondaTests(unittest.TestCase):')
if class_pos != -1:
    # Find the first method after the class definition
    first_method = content.find('    def test_', class_pos)
    if first_method != -1:
        # Insert helper methods before the first test method
        helpers = '''
    def assertDesktopContains(self, needle, msg=None):
        if needle not in DESKTOP:
            self.fail(msg or f"esperava encontrar '{needle}' em girotron_desktop.c")

    def assertDesktopLacks(self, needle, msg=None):
        if needle in DESKTOP:
            self.fail(msg or f"NAO devia encontrar '{needle}' em girotron_desktop.c")

    def assertSourceContains(self, needle, source=SONDA, msg=None):
        if needle not in source:
            self.fail(msg or f"esperava encontrar '{needle}' em {SONDA_PATH.name}")

    def assertSourceLacks(self, needle, source=SONDA, msg=None):
        if needle in source:
            self.fail(msg or f"NAO devia encontrar '{needle}' em {SONDA_PATH.name}")

'''
        content = content[:first_method] + helpers + content[first_method:]

with open(TEST_PATH, 'w', encoding='utf-8') as f:
    f.write(content)
print('Helper methods added')
