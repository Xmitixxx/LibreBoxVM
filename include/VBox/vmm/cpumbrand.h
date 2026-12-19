/* $Id$ */
/** @file
 * CPUM - Shared x86 brand and vendor label policy for the manager and VMM.
 * SPDX-License-Identifier: GPL-3.0-only
 */
#pragma once
#include <iprt/string.h>
#if defined(RT_ARCH_AMD64) || defined(RT_ARCH_X86)
# include <iprt/asm-amd64-x86.h>
#endif

/** Return a 12-byte CPUID signature or NULL for an unrecognized brand.
 *  Standard profiles use common x86 identities. Other labels require opt-in. */
static inline const char *CPUMBrandVendor(const char *pszBrand, bool *pfAdvanced)
{
    *pfAdvanced = true;
    if (!RTStrNICmp(pszBrand, "Mobile ", 7))
        pszBrand += 7;
    static const struct
    {
        const char *pszPrefix;
        char        szVendor[13];
    } s_aVendors[] =
    {
        { "Intel",     "GenuineIntel" },
        { "Celeron",   "GenuineIntel" },
        { "AMD",       "AuthenticAMD" },
        { "Athlon",    "AuthenticAMD" },
        { "VIA",       "CentaurHauls" },
        { "Zhaoxin",   "  Shanghai  " },
        { "Hygon",     "HygonGenuine" },
        { "Cyrix",     "CyrixInstead" },
        { "Transmeta", "GenuineTMx86" },

        /* Synthetic labels for catalog families without a native x86
           CPUID signature. Pad with spaces to occupy all three registers. */
        { "Ampere",       "Ampere      " },
        { "DEC",          "DEC         " },
        { "Freescale",    "Freescale   " },
        { "Fujitsu",      "Fujitsu     " },
        { "Hitachi",      "Hitachi     " },
        { "IBM",          "IBM         " },
        { "Loongson",     "Loongson    " },
        { "Microsoft",    "Microsoft   " },
        { "Motorola",     "Motorola    " },
        { "Motorola/IBM", "Motorola/IBM" },
        { "NEC",          "NEC         " },
        { "NVIDIA",       "NVIDIA      " },
        { "Qualcomm",     "Qualcomm    " },
        { "Sharp",        "Sharp       " },
        { "Texas",        "Texas Instr." },
    };
    for (unsigned i = 0; i < RT_ELEMENTS(s_aVendors); i++)
    {
        size_t const cch = strlen(s_aVendors[i].pszPrefix);
        if (   !RTStrNICmp(pszBrand, s_aVendors[i].pszPrefix, cch)
            && (pszBrand[cch] == ' ' || pszBrand[cch] == '(' || !pszBrand[cch]))
        {
            *pfAdvanced = (   (strcmp(s_aVendors[i].szVendor, "GenuineIntel")
                            && strcmp(s_aVendors[i].szVendor, "AuthenticAMD"))
                           || RTStrIStr(pszBrand, "Itanium")
                           || RTStrIStr(pszBrand, "i860")
                           || RTStrIStr(pszBrand, "i960")
                           || RTStrIStr(pszBrand, "XScale")
                           || !RTStrICmp(pszBrand, "Intel 4004")
                           || !RTStrICmp(pszBrand, "Intel 8008")
                           || !RTStrICmp(pszBrand, "Intel 8080")
                           || !RTStrICmp(pszBrand, "Intel 8085"));
            return s_aVendors[i].szVendor;
        }
    }
    return NULL;
}

/** Windows probes vendor-specific MSRs during early boot. A brand label
 *  cannot supply the MSRs or instruction semantics associated with another vendor. */
static inline bool CPUMWindowsBrandConflicts(const char *pszVendor, bool fAdvanced)
{
#if defined(RT_ARCH_AMD64) || defined(RT_ARCH_X86)
    return pszVendor
        && (   fAdvanced
            || (!strcmp(pszVendor, "GenuineIntel") && ASMIsAmdCpu())
            || (!strcmp(pszVendor, "AuthenticAMD") && ASMIsIntelCpu()));
#else
    RT_NOREF(pszVendor, fAdvanced);
    return false;
#endif
}
