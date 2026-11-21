#pragma once

// Rate of the guest clock (the time base `mftb` reads, see PPC_MFTB in ppc_context.h) relative to
// real time, 0 < k <= 1 (1 = real time). Takes effect at once and keeps the guest time continuous,
// so the game just slows down. Dev tool: RELIBERTY_TIMEBASE_SCALE sets the rate at startup, the
// live file `time_scale` in the debug directory changes it while the game runs.
void SetGuestTimeScale(double k);
