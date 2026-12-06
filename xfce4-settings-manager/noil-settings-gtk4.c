#include <garcon/garcon.h>
#include <gio/gdesktopappinfo.h>
#include <gtk/gtk.h>

static void show_error(GtkWindow *parent, const char *title, const char *detail)
{
	GtkAlertDialog *alert = gtk_alert_dialog_new("%s", title);
	gtk_alert_dialog_set_detail(alert, detail);
	gtk_alert_dialog_show(alert, parent);
	g_object_unref(alert);
}

static void launch(GtkListBox *list, GtkListBoxRow *row, gpointer data)
{
	(void)data;
	GAppInfo *app = g_object_get_data(G_OBJECT(row), "app");
	GdkAppLaunchContext *context = gdk_display_get_app_launch_context(gtk_widget_get_display(GTK_WIDGET(list)));
	GError *error = NULL;
	if (!g_app_info_launch(app, NULL, G_APP_LAUNCH_CONTEXT(context), &error)) {
		show_error(GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(list))), "Unable to open settings", error->message);
		g_error_free(error);
	}
	g_object_unref(context);
}

static void add_items(GtkListBox *list, GarconMenu *menu, const char *section, GHashTable *seen)
{
	GList *items = garcon_menu_get_elements(menu);
	for (GList *it = items; it; it = it->next) {
		GarconMenuElement *element = it->data;
		if (!garcon_menu_element_get_visible(element))
			continue;
		if (GARCON_IS_MENU(element)) {
			add_items(list, GARCON_MENU(element), garcon_menu_element_get_name(element), seen);
			continue;
		}
		if (!GARCON_IS_MENU_ITEM(element))
			continue;
		GarconMenuItem *item = GARCON_MENU_ITEM(element);
		const char *id = garcon_menu_item_get_desktop_id(item);
		if (!g_hash_table_add(seen, g_strdup(id)))
			continue;
		GFile *file = garcon_menu_item_get_file(item);
		char *path = g_file_get_path(file);
		GDesktopAppInfo *app = path ? g_desktop_app_info_new_from_filename(path) : NULL;
		g_object_unref(file);
		g_free(path);
		if (!app)
			continue;
		GtkWidget *row = gtk_list_box_row_new();
		GtkWidget *box = gtk_box_new(GTK_ORIENTATION_HORIZONTAL, 12);
		const char *name = garcon_menu_item_get_name(item);
		const char *comment = garcon_menu_item_get_comment(item);
		GIcon *icon = g_app_info_get_icon(G_APP_INFO(app));
		if (icon)
			gtk_box_append(GTK_BOX(box), gtk_image_new_from_gicon(icon));
		gtk_box_append(GTK_BOX(box), gtk_label_new(name));
		gtk_widget_set_margin_start(box, 12);
		gtk_widget_set_margin_top(box, 8);
		gtk_widget_set_margin_bottom(box, 8);
		gtk_list_box_row_set_child(GTK_LIST_BOX_ROW(row), box);
		gtk_widget_set_tooltip_text(row, comment);
		GString *terms = g_string_new(name);
		g_string_append_printf(terms, " %s %s", section, comment ? comment : "");
		for (GList *k = garcon_menu_item_get_keywords(item); k; k = k->next)
			g_string_append_printf(terms, " %s", (const char *)k->data);
		g_object_set_data_full(G_OBJECT(row), "terms", g_utf8_casefold(terms->str, -1), g_free);
		g_string_free(terms, TRUE);
		g_object_set_data_full(G_OBJECT(row), "section", g_strdup(section), g_free);
		g_object_set_data_full(G_OBJECT(row), "app", app, g_object_unref);
		g_object_set_data(G_OBJECT(row), "order", GUINT_TO_POINTER(g_hash_table_size(seen)));
		gtk_list_box_append(list, row);
	}
	g_list_free(items);
}

static void load_menu(GarconMenu *menu, GtkListBox *list)
{
	GError *error = NULL;
	if (!garcon_menu_load(menu, NULL, &error)) {
		show_error(GTK_WINDOW(gtk_widget_get_root(GTK_WIDGET(list))), "Unable to load settings", error->message);
		g_error_free(error);
		return;
	}
	gtk_list_box_remove_all(list);
	GHashTable *seen = g_hash_table_new_full(g_str_hash, g_str_equal, g_free, NULL);
	add_items(list, menu, "Settings", seen);
	g_hash_table_unref(seen);
}

static void header(GtkListBoxRow *row, GtkListBoxRow *previous, gpointer data)
{
	(void)data;
	const char *section = g_object_get_data(G_OBJECT(row), "section");
	GtkWidget *label = NULL;
	if (!previous || g_strcmp0(section, g_object_get_data(G_OBJECT(previous), "section"))) {
		label = gtk_label_new(section);
		gtk_label_set_xalign(GTK_LABEL(label), 0);
		gtk_widget_add_css_class(label, "heading");
		gtk_widget_set_margin_top(label, 12);
		gtk_widget_set_margin_bottom(label, 6);
	}
	gtk_list_box_row_set_header(row, label);
}

static gboolean match(GtkListBoxRow *row, gpointer query)
{
	return g_str_match_string(query, g_object_get_data(G_OBJECT(row), "terms"), TRUE);
}

static int rank(GtkListBoxRow *row, const char *query)
{
	if (!*query)
		return 0;
	GAppInfo *app = g_object_get_data(G_OBJECT(row), "app");
	const char *name = g_app_info_get_display_name(app);
	if (g_utf8_collate(name, query) == 0 || g_ascii_strcasecmp(name, query) == 0)
		return 0;
	return g_str_match_string(query, name, TRUE) ? 1 : 2;
}

static int compare(GtkListBoxRow *left, GtkListBoxRow *right, gpointer data)
{
	const char *query = gtk_editable_get_text(GTK_EDITABLE(data));
	int result = rank(left, query) - rank(right, query);
	if (result != 0)
		return result;
	return GPOINTER_TO_INT(g_object_get_data(G_OBJECT(left), "order"))
	     - GPOINTER_TO_INT(g_object_get_data(G_OBJECT(right), "order"));
}

static void search(GtkSearchEntry *entry, GtkListBox *list)
{
	const char *text = gtk_editable_get_text(GTK_EDITABLE(entry));
	gtk_list_box_invalidate_sort(list);
	gtk_list_box_set_filter_func(list, *text ? match : NULL, g_strdup(text), g_free);
}

static void first_match(GtkSearchEntry *entry, GtkListBox *list)
{
	search(entry, list);
	for (int i = 0; ; i++) {
		GtkListBoxRow *row = gtk_list_box_get_row_at_index(list, i);
		if (!row)
			return;
		if (gtk_widget_get_child_visible(GTK_WIDGET(row))) {
			launch(list, row, NULL);
			return;
		}
	}
}

static void activate(GtkApplication *app, gpointer data)
{
	(void)data;
	GtkWindow *window = gtk_application_get_active_window(app);
	if (window) {
		gtk_window_present(window);
		return;
	}
	window = GTK_WINDOW(gtk_application_window_new(app));
	gtk_window_set_title(window, "Settings");
	gtk_window_set_default_size(window, 620, 580);
	GtkWidget *body = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
	gtk_widget_set_margin_start(body, 18);
	gtk_widget_set_margin_end(body, 18);
	gtk_widget_set_margin_top(body, 12);
	gtk_widget_set_margin_bottom(body, 12);
	gtk_window_set_child(window, body);
	GtkWidget *entry = gtk_search_entry_new();
	gtk_search_entry_set_placeholder_text(GTK_SEARCH_ENTRY(entry), "Search settings");
	gtk_box_append(GTK_BOX(body), entry);
	GtkWidget *scroll = gtk_scrolled_window_new();
	gtk_widget_set_vexpand(scroll, TRUE);
	gtk_box_append(GTK_BOX(body), scroll);
	GtkWidget *list = gtk_list_box_new();
	gtk_list_box_set_selection_mode(GTK_LIST_BOX(list), GTK_SELECTION_NONE);
	gtk_list_box_set_placeholder(GTK_LIST_BOX(list), gtk_label_new("No matching settings"));
	gtk_list_box_set_header_func(GTK_LIST_BOX(list), header, NULL, NULL);
	gtk_list_box_set_sort_func(GTK_LIST_BOX(list), compare, g_object_ref(entry), g_object_unref);
	gtk_scrolled_window_set_child(GTK_SCROLLED_WINDOW(scroll), list);
	g_signal_connect(list, "row-activated", G_CALLBACK(launch), NULL);
	g_signal_connect(entry, "search-changed", G_CALLBACK(search), list);
	g_signal_connect(entry, "activate", G_CALLBACK(first_match), list);
	const char *relative = "menus/xfce-settings-manager.menu";
	char *path = g_build_filename(g_get_user_config_dir(), relative, NULL);
	const char *const *dirs = g_get_system_config_dirs();
	for (int i = 0; !g_file_test(path, G_FILE_TEST_IS_REGULAR) && dirs[i]; i++) {
		g_free(path);
		path = g_build_filename(dirs[i], relative, NULL);
	}
	GarconMenu *menu = garcon_menu_new_for_path(path);
	g_free(path);
	g_object_set_data_full(G_OBJECT(window), "menu", menu, g_object_unref);
	g_signal_connect_object(menu, "reload-required", G_CALLBACK(load_menu), list, 0);
	load_menu(menu, GTK_LIST_BOX(list));
	gtk_window_present(window);
	gtk_widget_grab_focus(entry);
}

int main(int argc, char **argv)
{
	garcon_set_environment("XFCE");
	GtkApplication *app = gtk_application_new("org.noil.Settings", G_APPLICATION_DEFAULT_FLAGS);
	g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
	int status = g_application_run(G_APPLICATION(app), argc, argv);
	g_object_unref(app);
	return status;
}
