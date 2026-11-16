#include "settings.h"

#include <string.h>

#include "nvm_flash.h"

/* Reserved page between OTA staging (ends 0x9D07DFFF) and the OTA flag
   page (0x9D07F000). Never written by the OTA path. */
#define SETTINGS_PAGE       0x9D07E000UL
#define SETTINGS_MAGIC      0x53455431UL   /* "SET1" */
#define SETTINGS_VERSION    1UL
#define SETTINGS_FLAG_AUTH  0x01U
#define SETTINGS_FLAG_NTP   0x02U

typedef struct
{
    uint32_t magic;
    uint32_t version;
    uint32_t crc;
    uint16_t nodeId;
    uint8_t  flags;
    uint8_t  rsvd;
    uint8_t  ntpIp[4];
    uint8_t  pad[12];
} SettingsRec;   /* 32 bytes = 8 flash words */

_Static_assert(sizeof(SettingsRec) == 32, "settings record must be 32 bytes");

static SettingsRec g_set = { 0 };

static uint32_t Settings_Crc(const uint8_t *p, uint32_t len)
{
    return NVM_Crc32(p, len);
}

static bool Settings_Valid(const SettingsRec *r)
{
    if ((r->magic != SETTINGS_MAGIC) || (r->version != SETTINGS_VERSION))
    {
        return false;
    }
    return Settings_Crc((const uint8_t *)r + 12, 20) == r->crc;
}

bool SETTINGS_Load(void)
{
    SettingsRec tmp;

    /* Flash is memory-mapped (0x9D...) on target; the host build resolves
       the same address through the nvm_flash RAM model. */
#ifdef UNIT_TEST_HOST
    memcpy(&tmp, NVM_TestHostPtr(SETTINGS_PAGE), sizeof(tmp));
#else
    memcpy(&tmp, (const void *)(uintptr_t)SETTINGS_PAGE, sizeof(tmp));
#endif
    if (!Settings_Valid(&tmp))
    {
        memset(&g_set, 0, sizeof(g_set));
        return false;
    }
    memcpy(&g_set, &tmp, sizeof(g_set));
    return true;
}

bool SETTINGS_Save(void)
{
    SettingsRec rec;
    uint32_t    i;

    memset(&rec, 0, sizeof(rec));
    rec.magic   = SETTINGS_MAGIC;
    rec.version = SETTINGS_VERSION;
    rec.nodeId  = g_set.nodeId;
    rec.flags   = g_set.flags;
    memcpy(rec.ntpIp, g_set.ntpIp, 4);
    rec.crc = Settings_Crc((const uint8_t *)&rec + 12, 20);

    if (!NVM_PageErase(SETTINGS_PAGE))
    {
        return false;
    }
    for (i = 0; i < (sizeof(rec) / sizeof(uint32_t)); i++)
    {
        uint32_t w;
        memcpy(&w, (const uint8_t *)&rec + i * 4U, 4U);
        if (!NVM_WordProgram(SETTINGS_PAGE + i * 4U, w))
        {
            return false;
        }
    }
    memcpy(&g_set, &rec, sizeof(g_set));
    return true;
}

uint16_t SETTINGS_NodeIdGet(void)
{
    return g_set.nodeId;
}

bool SETTINGS_NodeIdSet(uint16_t id)
{
    if ((id < 1U) || (id > 250U))
    {
        return false;
    }
    g_set.nodeId = id;
    return true;
}

bool SETTINGS_AuthEnabledGet(void)
{
    return (g_set.flags & SETTINGS_FLAG_AUTH) != 0U;
}

void SETTINGS_AuthEnabledSet(bool en)
{
    if (en) { g_set.flags |= SETTINGS_FLAG_AUTH; }
    else    { g_set.flags &= (uint8_t)~SETTINGS_FLAG_AUTH; }
}

bool SETTINGS_NtpServerGet(uint8_t ip[4])
{
    if ((g_set.flags & SETTINGS_FLAG_NTP) == 0U)
    {
        return false;
    }
    if (ip != NULL)
    {
        memcpy(ip, g_set.ntpIp, 4);
    }
    return true;
}

void SETTINGS_NtpServerSet(const uint8_t ip[4])
{
    if (ip == NULL)
    {
        g_set.flags &= (uint8_t)~SETTINGS_FLAG_NTP;
        return;
    }
    memcpy(g_set.ntpIp, ip, 4);
    g_set.flags |= SETTINGS_FLAG_NTP;
}

#ifdef UNIT_TEST_HOST
void SETTINGS_TestReset(void)
{
    memset(&g_set, 0, sizeof(g_set));
}
#endif
