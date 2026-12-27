import sys
sys.path.insert(0, r'C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\tests')
import test_girotron_sonda
import unittest

suite = unittest.TestSuite()
new_test_names = [
    'test_sonda_standalone_exists',
    'test_sonda_has_main',
    'test_sonda_read_only_var_run',
    'test_sonda_no_fork_alarm_sleep',
    'test_sonda_stat_then_open_regular',
    'test_sonda_fifo_not_opened',
    'test_sonda_tables_exist',
    'test_sonda_clipboard_atomic_write',
    'test_sonda_publish_prints_excerpt',
    'test_sonda_logs_from_end',
    'test_sonda_budget_reserve',
    'test_sonda_compact_service_status',
    'test_console_executes_sonda_binary',
    'test_console_no_embedded_console_probe_for_sonda',
    'test_console_shows_sonda_output',
    'test_sonda_source_files_listed',
    'test_status_log_written',
]
for name in new_test_names:
    suite.addTest(test_girotron_sonda.GiroTronSondaTests(name))

runner = unittest.TextTestRunner(verbosity=2)
result = runner.run(suite)
print(f'Tests run: {result.testsRun}, Failures: {len(result.failures)}, Errors: {len(result.errors)}')
