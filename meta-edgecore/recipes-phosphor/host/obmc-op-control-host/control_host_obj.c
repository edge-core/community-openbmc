#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include <errno.h>

#include <openbmc_intf.h>
#include <openbmc.h>

/* ------------------------------------------------------------------------- */
static const gchar* dbus_object_path = "/org/openbmc/control";
static const gchar* instance_name = "host0";
static const gchar* dbus_name = "org.openbmc.control.Host";

static GDBusObjectManagerServer *manager = NULL;

static gboolean
on_init(Control *control,
                GDBusMethodInvocation *invocation,
                gpointer user_data)
{
        control_complete_init(control,invocation);
        g_print("HostControl: initialized\n");
        return TRUE;
}

static gboolean
on_shutdown(ControlHost *host,
                GDBusMethodInvocation *invocation,
                gpointer user_data)
{
        int rc = 0;
        GError *error = NULL;
        GDBusConnection *connection =
                g_dbus_object_manager_server_get_connection(manager);

        g_print("Shutting down host\n");

        Control* control = object_get_control((Object*)user_data);
        control_host_complete_shutdown(host,invocation);

        return TRUE;
}

static gboolean
on_reboot(ControlHost *host,
                GDBusMethodInvocation *invocation,
                gpointer user_data)
{
        int rc = 0;
        int systemRet = 0;
        GError *error = NULL;
        GDBusConnection *connection =
                g_dbus_object_manager_server_get_connection(manager);

        g_print("Rebooting host\n");
        systemRet = system("/usr/bin/host_reboot.sh");

        if (systemRet != 0) {
                g_print("host_reboot.sh script run failed\n");
                return FALSE;
        }

        Control* control = object_get_control((Object*)user_data);
        control_host_complete_reboot(host,invocation);

        control_host_emit_booted(host);

        return TRUE;
}

static gboolean
on_boot(ControlHost *host,
                GDBusMethodInvocation *invocation,
                gpointer user_data)
{
        int rc = 0;
        GError *error = NULL;
        GDBusConnection *connection =
                g_dbus_object_manager_server_get_connection(manager);

        g_print("Booting host\n");

        Control* control = object_get_control((Object*)user_data);
        control_host_complete_boot(host,invocation);

        control_host_emit_booted(host);

        return TRUE;
}

static void
on_bus_acquired(GDBusConnection *connection,
                const gchar *name,
                gpointer user_data)
{
        ObjectSkeleton *object;
        manager = g_dbus_object_manager_server_new(dbus_object_path);

        gchar *s;
        s = g_strdup_printf("%s/%s",dbus_object_path,instance_name);
        object = object_skeleton_new(s);
        g_free(s);

        ControlHost* control_host = control_host_skeleton_new();
        object_skeleton_set_control_host(object, control_host);
        g_object_unref(control_host);

        Control* control = control_skeleton_new();
        object_skeleton_set_control(object, control);
        g_object_unref(control);

        //define method callbacks here
        g_signal_connect(control_host,
                        "handle-reboot",
                        G_CALLBACK(on_reboot),
                        object); /* user_data */
        g_signal_connect(control_host,
                        "handle-shutdown",
                        G_CALLBACK(on_shutdown),
                        object); /* user_data */
        g_signal_connect(control_host,
                        "handle-boot",
                        G_CALLBACK(on_boot),
                        object); /* user_data */
        g_signal_connect(control,
                        "handle-init",
                        G_CALLBACK(on_init),
                        NULL); /* user_data */

        control_host_set_debug_mode(control_host,0);
        control_host_set_flash_side(control_host,"primary");

        /* Export the object (@manager takes its own reference to @object) */
        g_dbus_object_manager_server_set_connection(manager, connection);
        g_dbus_object_manager_server_export(manager, G_DBUS_OBJECT_SKELETON(object));
        g_object_unref(object);
}

static void
on_name_acquired(GDBusConnection *connection,
                const gchar *name,
                gpointer user_data)
{
        g_print ("Acquired the name %s\n", name);
}

static void
on_name_lost(GDBusConnection *connection,
                const gchar *name,
                gpointer user_data)
{
        g_print ("Lost the name %s\n", name);
}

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
