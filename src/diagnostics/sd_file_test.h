#pragma once

// Runs only when explicitly requested through the serial monitor.
void sd_file_test_run();
void sd_file_read_test_run();
void sd_file_info_test_run();
void sd_file_list_test_run();
void sd_file_read_file_test_run(const char *relative_path);
void sd_file_write_test_run();
void sd_file_verify_test_run();
void sd_file_large_test_run();
// Escalera 1/2/4/8 MiB: escribe, verifica CRC, mide y borra cada archivo.
void sd_file_step_test_run(bool keep_wifi = false);
