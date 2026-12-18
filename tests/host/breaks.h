/* SPDX-License-Identifier: MPL-2.0 */
/* The host tests' user bank to start from: none (2026-11-20: the slice engine and its break pack gone; until then the
 * four breaks were attached here, as a player who installed them had them). */
#include "sample.h"

static void breaks_attach(void)
{
    smp_user_attach(0);
    smp_user_scan();
}
