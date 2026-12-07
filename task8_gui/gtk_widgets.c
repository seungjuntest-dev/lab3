/*
 * 과제 8-2. GTK+3 위젯 연습: 회원 정보 입력 폼
 *
 *  사용 위젯: GtkGrid(배치), GtkEntry, GtkSpinButton, GtkComboBoxText,
 *            GtkRadioButton, GtkCheckButton, GtkScale, GtkTextView,
 *            GtkButton, GtkMessageDialog, GtkStatusbar
 *  "제출" 을 누르면 입력값을 모아 대화상자로 보여 주고,
 *  슬라이더 값은 "value-changed" 시그널로 실시간 표시한다.
 *
 * 빌드: gcc gtk_widgets.c -o gtk_widgets $(pkg-config --cflags --libs gtk+-3.0)
 */
#include <gtk/gtk.h>

#if GLIB_CHECK_VERSION(2, 74, 0)
#define APP_FLAGS G_APPLICATION_DEFAULT_FLAGS
#else
#define APP_FLAGS G_APPLICATION_FLAGS_NONE
#endif

typedef struct {
    GtkWidget *window;
    GtkWidget *name;
    GtkWidget *age;
    GtkWidget *major;
    GtkWidget *male, *female;
    GtkWidget *agree;
    GtkWidget *scale, *scale_label;
    GtkWidget *memo;
    GtkWidget *status;
} Form;

static void on_scale_changed(GtkRange *range, gpointer data)
{
    Form *f = data;
    char buf[32];
    g_snprintf(buf, sizeof buf, "%d점", (int)gtk_range_get_value(range));
    gtk_label_set_text(GTK_LABEL(f->scale_label), buf);
}

static void on_submit(GtkButton *button, gpointer data)
{
    Form *f = data;
    (void)button;

    const char *name = gtk_entry_get_text(GTK_ENTRY(f->name));
    if (*name == '\0') {
        gtk_statusbar_push(GTK_STATUSBAR(f->status), 0, "이름을 입력하세요.");
        gtk_widget_grab_focus(f->name);
        return;
    }
    if (!gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(f->agree))) {
        gtk_statusbar_push(GTK_STATUSBAR(f->status), 0, "약관에 동의해야 합니다.");
        return;
    }

    gchar *major = gtk_combo_box_text_get_active_text(GTK_COMBO_BOX_TEXT(f->major));
    GtkTextBuffer *tb = gtk_text_view_get_buffer(GTK_TEXT_VIEW(f->memo));
    GtkTextIter s, e;
    gtk_text_buffer_get_bounds(tb, &s, &e);
    gchar *memo = gtk_text_buffer_get_text(tb, &s, &e, FALSE);

    GtkWidget *dlg = gtk_message_dialog_new(GTK_WINDOW(f->window), GTK_DIALOG_MODAL,
        GTK_MESSAGE_INFO, GTK_BUTTONS_OK,
        "이름: %s\n나이: %d\n전공: %s\n성별: %s\n만족도: %d점\n메모: %s",
        name,
        gtk_spin_button_get_value_as_int(GTK_SPIN_BUTTON(f->age)),
        major ? major : "-",
        gtk_toggle_button_get_active(GTK_TOGGLE_BUTTON(f->male)) ? "남" : "여",
        (int)gtk_range_get_value(GTK_RANGE(f->scale)),
        memo);
    gtk_window_set_title(GTK_WINDOW(dlg), "입력 결과");
    gtk_dialog_run(GTK_DIALOG(dlg));
    gtk_widget_destroy(dlg);

    gtk_statusbar_push(GTK_STATUSBAR(f->status), 0, "제출 완료");
    g_free(major);
    g_free(memo);
}

static void on_clear(GtkButton *button, gpointer data)
{
    Form *f = data;
    (void)button;
    gtk_entry_set_text(GTK_ENTRY(f->name), "");
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(f->age), 20);
    gtk_combo_box_set_active(GTK_COMBO_BOX(f->major), 0);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(f->male), TRUE);
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(f->agree), FALSE);
    gtk_range_set_value(GTK_RANGE(f->scale), 5);
    gtk_text_buffer_set_text(gtk_text_view_get_buffer(GTK_TEXT_VIEW(f->memo)), "", -1);
    gtk_statusbar_push(GTK_STATUSBAR(f->status), 0, "초기화했습니다.");
}

static GtkWidget *add_label(GtkGrid *grid, const char *text, int row)
{
    GtkWidget *l = gtk_label_new(text);
    gtk_widget_set_halign(l, GTK_ALIGN_END);
    gtk_grid_attach(grid, l, 0, row, 1, 1);
    return l;
}

static void activate(GtkApplication *app, gpointer user_data)
{
    Form *f = user_data;

    f->window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(f->window), "GTK 위젯 연습");
    gtk_window_set_default_size(GTK_WINDOW(f->window), 420, 460);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(f->window), vbox);

    GtkWidget *grid = gtk_grid_new();
    gtk_grid_set_row_spacing(GTK_GRID(grid), 6);
    gtk_grid_set_column_spacing(GTK_GRID(grid), 8);
    gtk_container_set_border_width(GTK_CONTAINER(grid), 12);
    gtk_box_pack_start(GTK_BOX(vbox), grid, TRUE, TRUE, 0);

    int row = 0;
    add_label(GTK_GRID(grid), "이름", row);
    f->name = gtk_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(f->name), "홍길동");
    gtk_widget_set_hexpand(f->name, TRUE);
    gtk_grid_attach(GTK_GRID(grid), f->name, 1, row++, 2, 1);

    add_label(GTK_GRID(grid), "나이", row);
    f->age = gtk_spin_button_new_with_range(1, 120, 1);
    gtk_spin_button_set_value(GTK_SPIN_BUTTON(f->age), 20);
    gtk_grid_attach(GTK_GRID(grid), f->age, 1, row++, 2, 1);

    add_label(GTK_GRID(grid), "전공", row);
    f->major = gtk_combo_box_text_new();
    const char *majors[] = { "컴퓨터공학", "전자공학", "소프트웨어학", "기타" };
    for (unsigned i = 0; i < G_N_ELEMENTS(majors); i++)
        gtk_combo_box_text_append_text(GTK_COMBO_BOX_TEXT(f->major), majors[i]);
    gtk_combo_box_set_active(GTK_COMBO_BOX(f->major), 0);
    gtk_grid_attach(GTK_GRID(grid), f->major, 1, row++, 2, 1);

    add_label(GTK_GRID(grid), "성별", row);
    f->male = gtk_radio_button_new_with_label(NULL, "남");
    f->female = gtk_radio_button_new_with_label_from_widget(GTK_RADIO_BUTTON(f->male), "여");
    gtk_grid_attach(GTK_GRID(grid), f->male, 1, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), f->female, 2, row++, 1, 1);

    add_label(GTK_GRID(grid), "만족도", row);
    f->scale = gtk_scale_new_with_range(GTK_ORIENTATION_HORIZONTAL, 0, 10, 1);
    gtk_scale_set_draw_value(GTK_SCALE(f->scale), FALSE);
    gtk_range_set_value(GTK_RANGE(f->scale), 5);
    gtk_widget_set_hexpand(f->scale, TRUE);
    f->scale_label = gtk_label_new("5점");
    g_signal_connect(f->scale, "value-changed", G_CALLBACK(on_scale_changed), f);
    gtk_grid_attach(GTK_GRID(grid), f->scale, 1, row, 1, 1);
    gtk_grid_attach(GTK_GRID(grid), f->scale_label, 2, row++, 1, 1);

    add_label(GTK_GRID(grid), "메모", row);
    GtkWidget *sw = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_shadow_type(GTK_SCROLLED_WINDOW(sw), GTK_SHADOW_IN);
    gtk_widget_set_vexpand(sw, TRUE);
    f->memo = gtk_text_view_new();
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(f->memo), GTK_WRAP_WORD_CHAR);
    gtk_container_add(GTK_CONTAINER(sw), f->memo);
    gtk_grid_attach(GTK_GRID(grid), sw, 1, row++, 2, 1);

    f->agree = gtk_check_button_new_with_label("개인정보 수집에 동의합니다");
    gtk_grid_attach(GTK_GRID(grid), f->agree, 1, row++, 2, 1);

    GtkWidget *bbox = gtk_button_box_new(GTK_ORIENTATION_HORIZONTAL);
    gtk_button_box_set_layout(GTK_BUTTON_BOX(bbox), GTK_BUTTONBOX_END);
    gtk_box_set_spacing(GTK_BOX(bbox), 6);
    GtkWidget *clear = gtk_button_new_with_label("초기화");
    GtkWidget *submit = gtk_button_new_with_label("제출");
    g_signal_connect(clear, "clicked", G_CALLBACK(on_clear), f);
    g_signal_connect(submit, "clicked", G_CALLBACK(on_submit), f);
    gtk_container_add(GTK_CONTAINER(bbox), clear);
    gtk_container_add(GTK_CONTAINER(bbox), submit);
    gtk_grid_attach(GTK_GRID(grid), bbox, 0, row++, 3, 1);

    f->status = gtk_statusbar_new();
    gtk_box_pack_end(GTK_BOX(vbox), f->status, FALSE, FALSE, 0);
    gtk_statusbar_push(GTK_STATUSBAR(f->status), 0, "정보를 입력하세요.");

    gtk_widget_show_all(f->window);
}

int main(int argc, char *argv[])
{
    static Form form;
    GtkApplication *app = gtk_application_new("kr.ac.lab3.widgets", APP_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), &form);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
