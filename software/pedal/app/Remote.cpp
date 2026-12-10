#include "app/Remote.h"

#include <strings.h>

#include "app/App.h"
#include "app/Commands.h"
#include "lib/params/ParamText.h"
#include "platform/Console.h"

void Remote_PrintStatus()
{
    Commands_Run("status", Console_Write);
}

void Remote_HandleLine(const char *line)
{
    while (*line == ' ') line++;
    if (strncasecmp(line, "cpu", 3) == 0 && (line[3] == '\0' || line[3] == ' ')) {
        float average, peak;
        App_CpuLoad(&average, &peak);
        char a[16], p[16];
        FormatValue(average, a, sizeof(a));
        FormatValue(peak, p, sizeof(p));
        Console_Printf("cpu average %s%% peak %s%% (since the last 'cpu')\nok\n", a, p);
        return;
    }
    Commands_Run(line, Console_Write);
}
