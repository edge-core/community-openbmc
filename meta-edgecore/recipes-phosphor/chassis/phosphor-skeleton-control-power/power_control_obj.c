#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <dirent.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <syslog.h>
#include <openbmc_intf.h>
#include <openbmc.h>
#include <errno.h>

#include "power_control_obj.h"
/* ------------------------------------------------------------------------- */
static const gchar* dbus_object_path = "/org/openbmc/control";
static const gchar* instance_name = "power0";
static const gchar* dbus_name = "org.openbmc.control.Power";

static int g_pwr_lost = 0;

static GDBusObjectManagerServer *manager = NULL;

time_t pgood_timeout_start = 0;

static int g_rst_cause_set_dbus_chk_flag = 0;
static int g_rst_cause_status = 0;
enum ipmi_rst_cause_check_error
{
    RST_REASON_SHOW_NOTHING = 0,
    RST_REASON_SHOW_ERROR ,
    RST_REASON_SHOW_SUCCESS,
};
enum ipmi_cpucpld_rst_cause_status
{
    RST_REASON_INIT_STATUS = 0,
    RST_REASON_CPU_WDT,
    RST_REASON_Manu_RST,
    RST_REASON_POWER_ON,
    RST_REASON_SOFTWARE,
    RST_REASON_CRITICAL,
};

int get_cpld_hwmonIdx(void)
{
    char  path[80];
    sprintf(path, SYS_I2C_DEV_PATH_FMT, cpu_fpga_i2c_bus, cpu_fpga_i2c_addr);
    DIR  *dirPtr;
    struct dirent *dir;
    dirPtr = opendir(path);
    int hwmIdx;
    if( dirPtr ){
        while ((dir = readdir(dirPtr)) != NULL){
            if( strstr(dir->d_name, "hwmon") ){
                sscanf(dir->d_name, "hwmon%d", &hwmIdx);
                closedir(dirPtr);
                return hwmIdx;
            }
        }
        closedir(dirPtr);
        return -1;
    }
    return -1;
}

int get_power_good_info(int hwmIdx, char *sysfs_name)
{
    int value = 1;
    char path[80];
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    strcat(path, sysfs_name);
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    int ret = fscanf(io, "%x", &value);
    fclose(io);
    if( ret > 0 ){
        return value;
    }
    else{
        return -1;
    }
}

int get_restart_cause(int hwmIdx, char *sysfs_name)
{
    int value = 1;
    char path[80];
    sprintf(path, SYS_HWMON_PATH_FMT, hwmIdx);
    strcat(path, sysfs_name);
    FILE *io = fopen(path, "r");
    if( !io ){
        return -1;
    }
    int ret = fscanf(io, "%d", &value);
    fclose(io);
    if( ret > 0 ){
        return value;
    }
    else{
        return -1;
    }
}

static int ec_get_power_good(void)
{
    /* please implement get power good status for each project */
    int hwmonIdx = get_cpld_hwmonIdx();
    if( hwmonIdx < 0 ){
        return 0;
    }

    int pwgd_mask = get_power_good_info(hwmonIdx, CPU_POWER_GOOD);
    if( pwgd_mask == POWER_GOOD ) return 1;
    return 0;
}

static int ec_get_cpld_reset_cause(char *restart_reason, int *status)
{
    int ret = 0;
    int rst_val = 0;
    char cmd[250] = "busctl set-property xyz.openbmc_project.State.Host \
                    /xyz/openbmc_project/state/host0 xyz.openbmc_project.State.Host RestartCause \
                    s xyz.openbmc_project.State.Host.RestartCause.";
    char reason_cmd[32] = {0};

    int hwmonIdx = get_cpld_hwmonIdx();
    if( hwmonIdx < 0 ){
        *status = -2;
        return RST_REASON_SHOW_NOTHING;
    }

    if( (get_restart_cause(hwmonIdx, (char*)"reason_system_button")) &&
        (g_rst_cause_status!=RST_REASON_Manu_RST) )
    {
        strcpy(reason_cmd, "ResetButton");
        strcpy(restart_reason, reason_cmd);
    }
    else if( (get_restart_cause(hwmonIdx, (char*)"reason_ec_wtd")) &&
             (g_rst_cause_status!=RST_REASON_CPU_WDT) )
    {
        strcpy(reason_cmd, "WatchdogTimer");
        strcpy(restart_reason, reason_cmd);
    }
    else if( (get_restart_cause(hwmonIdx, (char*)"reason_cpu_wtd")) &&
             (g_rst_cause_status!=RST_REASON_CPU_WDT) )
    {
        strcpy(reason_cmd, "WatchdogTimer");
        strcpy(restart_reason, reason_cmd);
    }
    else if( (get_restart_cause(hwmonIdx, (char*)"reason_power_button")) &&
             (g_rst_cause_status!=RST_REASON_POWER_ON) )
    {
        strcpy(reason_cmd, "PowerButton");
        strcpy(restart_reason, reason_cmd);
    }
    else if( (get_restart_cause(hwmonIdx, (char*)"reason_power_on")) &&
             (g_rst_cause_status!=RST_REASON_POWER_ON) )
    {
        strcpy(reason_cmd, "PowerButton");
        strcpy(restart_reason, reason_cmd);
    }
    else if( (get_restart_cause(hwmonIdx, (char*)"reason_cpu_warm")) &&
             (g_rst_cause_status!=RST_REASON_SOFTWARE) )
    {
        strcpy(reason_cmd, "OemCommand");
        strcpy(restart_reason, reason_cmd);
    }
    else if( (get_restart_cause(hwmonIdx, (char*)"reason_cpu_cold")) &&
             (g_rst_cause_status!=RST_REASON_SOFTWARE) )
    {
        strcpy(reason_cmd, "OemCommand");
        strcpy(restart_reason, reason_cmd);
    }
    else if( (get_restart_cause(hwmonIdx, (char*)"reason_dimm_crit")) &&
             (g_rst_cause_status!=RST_REASON_CRITICAL) )
    {
        strcpy(reason_cmd, "OemCommand");
        strcpy(restart_reason, reason_cmd);
    }
    else
    {
        *status = -3;
        return RST_REASON_SHOW_NOTHING;
    }

    strcat(cmd, reason_cmd);
    ret = system(cmd);
    if( ret != 0 )
    {
        g_rst_cause_status = RST_REASON_INIT_STATUS;
        if(g_rst_cause_set_dbus_chk_flag!=RST_REASON_SHOW_ERROR)
        {
            g_rst_cause_set_dbus_chk_flag = RST_REASON_SHOW_ERROR;
            *status = ret;
            return RST_REASON_SHOW_ERROR;
        }
        else
        {
            *status = ret;
            return RST_REASON_SHOW_NOTHING;
        }
    }
    else
    {
        g_rst_cause_status = RST_REASON_Manu_RST;
        if(g_rst_cause_set_dbus_chk_flag!=RST_REASON_SHOW_SUCCESS)
        {
            g_rst_cause_set_dbus_chk_flag = RST_REASON_SHOW_SUCCESS;
            *status = ret;
            return RST_REASON_SHOW_SUCCESS;
        }
        else
        {
            *status = ret;
            return RST_REASON_SHOW_NOTHING;
        }
    }
}

static int ec_set_cpu_state(int state)
{
    int ret = 0;
    char command[40];

    sprintf(command, "/usr/bin/control_dev_power.sh ");
    if( state ){
        strcat(command, "on");
    }
    else{
        strcat(command, "off");
    }

    ret = system(command);
    if( ret != 0 ){
        return 1;
    }
    else{
        return 0;
    }
}
static gboolean
poll_pgood(gpointer user_data)
{
        ControlPower *control_power = object_get_control_power((Object*)user_data);
        Control* control = object_get_control((Object*)user_data);
        char  pgodBuf[8];
        int sz, pgoodfd;

        guint poll_int = control_get_poll_interval(control);
        if(poll_int == 0)
        {
                g_print("ERROR PowerControl: Poll interval cannot be 0\n");
                return FALSE;
        }
        //handle timeout
        time_t current_time = time(NULL);
        uint8_t pgood_state;
        uint8_t rst_chk_state;
        int  status = -10;
        char  restart_reason_str[32];

        pgood_state = ec_get_power_good();
        rst_chk_state = ec_get_cpld_reset_cause(restart_reason_str, &status);

        if(rst_chk_state == RST_REASON_SHOW_ERROR)
        {
            g_print("RestartCause D-Bus setting failed(restart_reason:%s, ret:%d).\n", restart_reason_str, status);
        }
        if(rst_chk_state == RST_REASON_SHOW_SUCCESS)
        {
            g_print("RestartCause D-Bus setting successed.\n");
        }

        //if changed, set property and emit signal
        if(pgood_state != control_power_get_pgood(control_power))
        {
                control_power_set_pgood(control_power, pgood_state);
                if(pgood_state == 0)
                {
                        control_power_emit_power_lost(control_power);
                        g_pwr_lost = 1;
                }
                else
                {
                        control_power_emit_power_good(control_power);
                        g_pwr_lost = 0;
                }
        }

        //pgood is not at desired state yet
        if( pgood_state != control_power_get_state(control_power) )
        {
                if( pgood_state == 1 ) {
                        control_power_set_state(control_power, 1);
                }
        }
        else
        {
        }
        return TRUE;
}

/* Handler for BootProgress signal from BootProgress sensor */
static void
on_boot_progress(GDBusConnection *connection,
                const gchar *sender_name,
                const gchar *object_path,
                const gchar *interface_name,
                const gchar *signal_name,
                GVariant *parameters,
                gpointer user_data)
{
        gchar *interface;
        GVariantIter *properties;
        GVariantIter *dummy;
        gchar *boot_progress = NULL;
        gchar *property;
        GVariant *value;
        int ignore, i;

        if(!parameters)
                return;

        /* prevent release again */
        if(g_pwr_lost)
                return;

        g_variant_get(parameters, "(&sa{sv}as)", &interface, &properties, &dummy);
        for(i = 0; g_variant_iter_next(properties, "{&sv}", &property, &value); i++)
        {
                if (strcmp(property, "BootProgress") == 0)
                {
                        gchar* tmp;
                        g_variant_get(value, "&s", &tmp);
                        boot_progress = g_strdup(tmp);
                        g_print("BootProgress: %s, idx:%d\n", boot_progress, i);
                        g_variant_unref(value);
                }
        }

        g_variant_iter_free(properties);
        g_variant_iter_free(dummy);
        if (boot_progress == NULL)
                return;

        /* Release PCI reset when FW boot progress goes beyond 'Baseboard Init' */
        ignore = strcmp(boot_progress,
                "xyz.openbmc_project.State.Boot.Progress.ProgressStages.MotherboardInit") == 0;
        g_free(boot_progress);

        if (ignore)
                return;
}

static gboolean
on_set_power_state(ControlPower *pwr,
                GDBusMethodInvocation *invocation,
                guint state,
                gpointer user_data)
{
        Control* control = object_get_control((Object*)user_data);
        if(state > 1)
        {
                g_dbus_method_invocation_return_dbus_error(invocation,
                                "org.openbmc.ControlPower.Error.Failed",
                                "Invalid power state");
                return TRUE;
        }
        // return from method call
        control_power_complete_set_power_state(pwr,invocation);
        if(state == control_power_get_state(pwr))
        {
                g_print("Power already at requested state: %d\n",state);
        }
        else
        {
                ec_set_cpu_state(state);
                control_power_set_state(pwr,state);
        }

        return TRUE;
}

static gboolean
on_init(Control *control,
                GDBusMethodInvocation *invocation,
                gpointer user_data)
{
        ControlPower *control_power = object_get_control_power((Object*)user_data);
        pgood_timeout_start = 0;
        control_power_set_pgood(control_power, ec_get_power_good());
        control_complete_init(control,invocation);
        return TRUE;
}

static gboolean
on_get_power_state(ControlPower *pwr,
                GDBusMethodInvocation *invocation,
                gpointer user_data)
{
        guint pgood = control_power_get_pgood(pwr);
        control_power_complete_get_power_state(pwr,invocation,pgood);
        return TRUE;
}

static void
on_bus_acquired(GDBusConnection *connection,
                const gchar *name,
                gpointer user_data)
{
        ObjectSkeleton *object;
        cmdline *cmd = user_data;
        if(cmd->argc < 3)
        {
                g_print("Usage: power_control.exe [poll interval] [timeout]\n");
                return;
        }
        manager = g_dbus_object_manager_server_new(dbus_object_path);
        gchar *s;

        s = g_strdup_printf("%s/%s",dbus_object_path,instance_name);
        object = object_skeleton_new(s);
        g_free(s);

        ControlPower* control_power = control_power_skeleton_new();
        object_skeleton_set_control_power(object, control_power);
        g_object_unref(control_power);

        Control* control = control_skeleton_new();
        object_skeleton_set_control(object, control);
        g_object_unref(control);

        //define method callbacks here
        g_signal_connect(control_power,
                        "handle-set-power-state",
                        G_CALLBACK(on_set_power_state),
                        object); /* user_data */

        g_signal_connect(control_power,
                        "handle-get-power-state",
                        G_CALLBACK(on_get_power_state),
                        NULL); /* user_data */

        g_signal_connect(control,
                        "handle-init",
                        G_CALLBACK(on_init),
                        object); /* user_data */

        /* Listen for BootProgress signal from BootProgress sensor */
        g_dbus_connection_signal_subscribe(connection,
                        NULL, /* service */
                        "org.freedesktop.DBus.Properties", /* interface_name */
                        "PropertiesChanged", /* member: name of the signal */
                        "/xyz/openbmc_project/state/host0", /* obj path */
                        NULL, /* arg0 */
                        G_DBUS_SIGNAL_FLAGS_NONE,
                        (GDBusSignalCallback) on_boot_progress,
                        object, /* user data */
                        NULL );

        /* Export the object (@manager takes its own reference to @object) */
        g_dbus_object_manager_server_set_connection(manager, connection);
        g_dbus_object_manager_server_export(manager, G_DBUS_OBJECT_SKELETON(object));
        g_object_unref(object);

        //start poll
        pgood_timeout_start = 0;
        int poll_interval = atoi(cmd->argv[1]);
        int pgood_timeout = atoi(cmd->argv[2]);
        if(poll_interval < 500 || pgood_timeout <5) {
                g_print("ERROR PowerControl: poll_interval < 500 or pgood_timeout < 5\n");
                exit(-1);
        } else {
                control_set_poll_interval(control,poll_interval);
                control_power_set_pgood_timeout(control_power,pgood_timeout);
                g_timeout_add(poll_interval, poll_pgood, object);
        }
}

static void
on_name_acquired(GDBusConnection *connection,
                const gchar *name,
                gpointer user_data)
{
        g_print("on_name required:%s\n", name);
}

static void
on_name_lost(GDBusConnection *connection,
                const gchar *name,
                gpointer user_data)
{
        g_print("on_name_lost:%s\n", name);
}

/*----------------------------------------------------------------*/
/* Main Event Loop                                                */

gint
main(gint argc, gchar *argv[])
{
        GMainLoop *loop;
        cmdline cmd;
        cmd.argc = argc;
        cmd.argv = argv;

        guint id;
        loop = g_main_loop_new(NULL, FALSE);

        id = g_bus_own_name(DBUS_TYPE,
                        dbus_name,
                        G_BUS_NAME_OWNER_FLAGS_ALLOW_REPLACEMENT |
                        G_BUS_NAME_OWNER_FLAGS_REPLACE,
                        on_bus_acquired,
                        on_name_acquired,
                        on_name_lost,
                        &cmd,
                        NULL);

        g_main_loop_run(loop);

        g_bus_unown_name(id);
        g_main_loop_unref(loop);
        return 0;
}
