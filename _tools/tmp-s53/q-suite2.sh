#!/bin/bash
grep -a -A 12 'FAIL: test_auto_boot_hcd_flag_selects_the_matching_menu_row' /tmp/suite.log | head -20