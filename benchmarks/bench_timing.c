#include "core.h"

#ifdef TERMAGE_BENCH_INSTRUMENT
static double s_scaleCompositeMs;

void BenchTiming_Reset(void)
{
    s_scaleCompositeMs = 0.0;
}

double BenchTiming_ScaleCompositeMs(void)
{
    return s_scaleCompositeMs;
}

void BenchTiming_RecordScaleComposite(double milliseconds)
{
    s_scaleCompositeMs += milliseconds;
}
#endif
