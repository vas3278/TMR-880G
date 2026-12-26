# EXP083 bench candidate
Baseline EXP082; branch test/sql-exp-083. No changes to EXP082 scoring coefficients.
WFI deliberately deferred: existing SysTick period 10 ms, sample cadence 1 ms. BK4819 stays powered.
W83 default 115200, use 230400 if loss; 460800 experimental. No new compression. MONITOR and SQL0 transitions only, not full raw stream. Timestamps are scheduler timestamps. Manual save can reset W83 session.
CI checks host tests, decoder, ARM build, Flash <=60 KiB, static RAM <=13 KiB (at least 3 KiB available for stack and other dynamic use, not a measured high water mark).
Bench checklist: verify default EEPROM migration and unchanged settings write suppression; three VRS scan with 2 ms guard; AUTO/SYL and all PTT; valid/invalid windows; MONITOR/SQL0; UART drops and CRC at 115200/230400; LCD transitions and no missed samples; measure stack high water and current; replay AUTO_FM_v2 and compare masks on identical input; 72h endurance.
Not a stable release until hardware and calibrated replay pass. Existing main unchanged.
