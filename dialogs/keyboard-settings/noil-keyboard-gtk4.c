#include <gtk/gtk.h>
#include <xfconf/xfconf.h>

static GtkWidget *label(const char *text, const char *style)
{
	GtkWidget *widget = gtk_label_new(text);
	gtk_label_set_xalign(GTK_LABEL(widget), 0);
	gtk_label_set_wrap(GTK_LABEL(widget), TRUE);
	if (style)
		gtk_widget_add_css_class(widget, style);
	return widget;
}

static GtkWidget *section(GtkWidget *parent, const char *title)
{
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 14);
	gtk_box_append(GTK_BOX(parent), label(title, "title-2"));
	gtk_widget_add_css_class(box, "keyboard-group");
	gtk_box_append(GTK_BOX(parent), box);
	return box;
}

static GtkWidget *control(GtkWidget *group, const char *icon, const char *name,
                          const char *detail, GtkWidget *widget)
{
	GtkWidget *row = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	GtkWidget *labels = gtk_box_new(GTK_ORIENTATION_VERTICAL, 2);
	gtk_box_append(GTK_BOX(group), row);
	gtk_box_append(GTK_BOX(row), gtk_image_new_from_icon_name(icon));
	gtk_box_append(GTK_BOX(row), labels);
	gtk_widget_set_hexpand(labels, TRUE);
	gtk_box_append(GTK_BOX(labels), label(name, "heading"));
	gtk_box_append(GTK_BOX(labels), label(detail, "keyboard-detail"));
	gtk_widget_set_valign(widget, GTK_ALIGN_CENTER);
	gtk_box_append(GTK_BOX(row), widget);
	gtk_accessible_update_property(GTK_ACCESSIBLE(widget),
		GTK_ACCESSIBLE_PROPERTY_LABEL, name, GTK_ACCESSIBLE_PROPERTY_DESCRIPTION, detail, -1);
	return row;
}

static GtkWidget *bound_switch(XfconfChannel *channel, const char *property)
{
	GtkWidget *widget = gtk_switch_new();
	gtk_switch_set_active(GTK_SWITCH(widget), TRUE);
	xfconf_g_property_bind(channel, property, G_TYPE_BOOLEAN, widget, "active");
	return widget;
}

static void open_page(GtkButton *button, gpointer page)
{
	GError *error = NULL;
	GdkAppLaunchContext *context = gdk_display_get_app_launch_context(gtk_widget_get_display(GTK_WIDGET(button)));
	char *command = g_strdup_printf("xfce4-keyboard-settings --page %s", (const char *)page);
	GAppInfo *editor = g_app_info_create_from_commandline(command, "Keyboard",
		G_APP_INFO_CREATE_SUPPORTS_STARTUP_NOTIFICATION, &error);
	g_free(command);
	gboolean launched = editor && g_app_info_launch(editor, NULL, G_APP_LAUNCH_CONTEXT(context), &error);
	g_clear_object(&editor);
	g_object_unref(context);
	if (launched)
		return;
	GtkAlertDialog *alert = gtk_alert_dialog_new("Unable to open keyboard settings");
	gtk_alert_dialog_set_detail(alert, error->message);
	gtk_alert_dialog_show(alert, GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(button))));
	g_object_unref(alert);
	g_error_free(error);
}

static GtkWidget *navigation_item(const char *icon, const char *title)
{
	GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
	gtk_box_append(GTK_BOX(box), gtk_image_new_from_icon_name(icon));
	gtk_box_append(GTK_BOX(box), label(title, NULL));
	return box;
}

static void activate(GtkApplication *app, gpointer data)
{
	(void)data;
	GtkWindow *existing = gtk_application_get_active_window(app);
	if (existing) {
		gtk_window_present(existing);
		return;
	}
	GtkWidget *window = gtk_application_window_new(app);
	gtk_window_set_title(GTK_WINDOW(window), "Keyboard");
	gtk_window_set_default_size(GTK_WINDOW(window), 860, 530);
	gtk_widget_add_css_class(window, "noil-preferences");

	GtkWidget *body = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 0);
	gtk_window_set_child(GTK_WINDOW(window), body);
	GtkWidget *sidebar = gtk_box_new(GTK_ORIENTATION_VERTICAL, 6);
	gtk_widget_add_css_class(sidebar, "keyboard-sidebar");
	gtk_box_append(GTK_BOX(body), sidebar);
	GtkWidget *current = navigation_item("input-keyboard-symbolic", "Behavior");
	gtk_widget_add_css_class(current, "keyboard-selected");
	gtk_box_append(GTK_BOX(sidebar), current);
	const char *names[] = {"Shortcuts", "Layout"};
	const char *icons[] = {"preferences-desktop-keyboard-shortcuts-symbolic", "input-keyboard-symbolic"};
	const char *pages[] = {"shortcuts", "layout"};
	for (guint i = 0; i < G_N_ELEMENTS(names); i++) {
		GtkWidget *button = gtk_button_new();
		gtk_button_set_child(GTK_BUTTON(button), navigation_item(icons[i], names[i]));
		gtk_accessible_update_property(GTK_ACCESSIBLE(button), GTK_ACCESSIBLE_PROPERTY_LABEL, names[i], -1);
		gtk_box_append(GTK_BOX(sidebar), button);
		g_signal_connect(button, "clicked", G_CALLBACK(open_page), (gpointer)pages[i]);
	}

	GtkWidget *scroll = gtk_scrolled_window_new();
	gtk_widget_set_hexpand(scroll, TRUE);
	gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll), GTK_POLICY_NEVER, GTK_POLICY_AUTOMATIC);
	gtk_box_append(GTK_BOX(body), scroll);
	GtkWidget *content = gtk_box_new(GTK_ORIENTATION_VERTICAL, 12);
	gtk_widget_add_css_class(content, "keyboard-content");
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), content);
	XfconfChannel *keys = xfconf_channel_get("keyboards");
	GtkWidget *typing = section(content, "Typing");
	GtkWidget *repeat = bound_switch(keys, "/Default/KeyRepeat");
	control(typing, "view-refresh-symbolic", "Key repeat", "Allow a key to repeat when held down.", repeat);
	GtkAdjustment *delay = gtk_adjustment_new(500, 10, 1000, 1, 10, 0);
	GtkWidget *value = gtk_spin_button_new(delay, 1, 0);
	GtkWidget *row = control(typing, "preferences-system-time-symbolic", "Repeat delay", "Time before the key starts repeating, in milliseconds.", value);
	GtkWidget *scale = gtk_scale_new(GTK_ORIENTATION_HORIZONTAL, delay);
	gtk_accessible_update_property(GTK_ACCESSIBLE(scale), GTK_ACCESSIBLE_PROPERTY_LABEL, "Repeat delay in milliseconds", -1);
	gtk_box_append(GTK_BOX(typing), scale);
	xfconf_g_property_bind(keys, "/Default/KeyRepeat/Delay", G_TYPE_INT, delay, "value");
	g_object_bind_property(repeat, "active", row, "sensitive", G_BINDING_SYNC_CREATE);
	g_object_bind_property(repeat, "active", scale, "sensitive", G_BINDING_SYNC_CREATE);

	GtkAdjustment *rate = gtk_adjustment_new(20, 1, 250, 1, 10, 0);
	GtkWidget *rate_row = control(typing, "input-keyboard-symbolic", "Repeat rate",
		"Number of repeats per second.", gtk_spin_button_new(rate, 1, 0));
	xfconf_g_property_bind(keys, "/Default/KeyRepeat/Rate", G_TYPE_INT, rate, "value");
	g_object_bind_property(repeat, "active", rate_row, "sensitive", G_BINDING_SYNC_CREATE);
	control(typing, "input-keyboard-symbolic", "Restore Num Lock",
		"Restore the previous Num Lock state at login.", bound_switch(keys, "/Default/RestoreNumlock"));

	GtkWidget *cursor = section(content, "Cursor");
	XfconfChannel *xsettings = xfconf_channel_get("xsettings");
	GtkWidget *blink = bound_switch(xsettings, "/Net/CursorBlink");
	control(cursor, "insert-text-symbolic", "Blink cursor", "Make the text cursor blink in text fields.",
		blink);
	GtkAdjustment *interval = gtk_adjustment_new(1000, 100, 2000, 1, 10, 0);
	GtkWidget *blink_row = control(cursor, "preferences-system-time-symbolic", "Blink interval",
		"Duration of a cursor blink cycle in milliseconds.", gtk_spin_button_new(interval, 1, 0));
	xfconf_g_property_bind(xsettings, "/Net/CursorBlinkTime", G_TYPE_INT, interval, "value");
	g_object_bind_property(blink, "active", blink_row, "sensitive", G_BINDING_SYNC_CREATE);
	GtkWidget *entry = gtk_entry_new();
	gtk_entry_set_placeholder_text(GTK_ENTRY(entry), "Type here to try the keyboard settings");
	gtk_box_append(GTK_BOX(cursor), label("Test area", "heading"));
	gtk_box_append(GTK_BOX(cursor), entry);
	gtk_accessible_update_property(GTK_ACCESSIBLE(entry), GTK_ACCESSIBLE_PROPERTY_LABEL, "Test area", -1);
	gtk_window_present(GTK_WINDOW(window));
}

int main(int argc, char **argv)
{
	GError *error = NULL;
	if (!xfconf_init(&error)) {
		g_printerr("%s\n", error->message);
		g_error_free(error);
		return 1;
	}
	GtkApplication *app = gtk_application_new("org.noil.Keyboard", G_APPLICATION_DEFAULT_FLAGS);
	g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
	int status = g_application_run(G_APPLICATION(app), argc, argv);
	g_object_unref(app);
	xfconf_shutdown();
	return status;
}
