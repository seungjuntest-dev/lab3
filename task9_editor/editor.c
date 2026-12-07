/*
 * 과제 9. GTK+3 파일 편집기 (Simple Text Editor)
 *
 * 기능
 *  - 파일: 새로 만들기(Ctrl+N), 열기(Ctrl+O), 저장(Ctrl+S), 다른 이름으로 저장(Ctrl+Shift+S), 종료(Ctrl+Q)
 *  - 편집: 잘라내기/복사/붙여넣기(Ctrl+X/C/V), 모두 선택(Ctrl+A)
 *  - 찾기(Ctrl+F): 검색창에서 Enter 를 누를 때마다 다음 결과로 이동 (끝에 닿으면 처음부터)
 *  - 보기: 자동 줄바꿈 켜기/끄기, 고정폭 글꼴
 *  - 제목 표시줄에 파일 이름과 수정 여부(*) 표시
 *  - 상태 표시줄에 커서 위치(줄, 칸)와 전체 줄 수 표시
 *  - 저장하지 않은 변경이 있으면 새로 만들기/열기/종료 전에 저장 여부 확인
 *  - 명령행 인자로 파일을 주면 바로 연다:  ./editor 파일이름
 *
 * 빌드: make   (또는 gcc editor.c -o editor $(pkg-config --cflags --libs gtk+-3.0))
 */
#include <gtk/gtk.h>
#include <string.h>

#if GLIB_CHECK_VERSION(2, 74, 0)
#define APP_FLAGS (G_APPLICATION_DEFAULT_FLAGS | G_APPLICATION_HANDLES_OPEN)
#else
#define APP_FLAGS (G_APPLICATION_FLAGS_NONE | G_APPLICATION_HANDLES_OPEN)
#endif

typedef struct {
    GtkWidget *window;
    GtkWidget *view;
    GtkTextBuffer *buffer;
    GtkWidget *status;
    GtkWidget *search_bar;
    GtkWidget *search_entry;
    GtkWidget *wrap_item;
    char *filename;              /* NULL 이면 아직 이름 없는 새 문서 */
} Editor;

/* ------------------------------------------------------------------ */
/* 제목 / 상태 표시줄                                                  */
/* ------------------------------------------------------------------ */
static void update_title(Editor *ed)
{
    gchar *base = ed->filename ? g_path_get_basename(ed->filename) : g_strdup("제목 없음");
    gchar *title = g_strdup_printf("%s%s - Lab3 Editor",
                                   gtk_text_buffer_get_modified(ed->buffer) ? "*" : "", base);
    gtk_window_set_title(GTK_WINDOW(ed->window), title);
    g_free(title);
    g_free(base);
}

static void update_status(Editor *ed)
{
    GtkTextIter it;
    gtk_text_buffer_get_iter_at_mark(ed->buffer, &it, gtk_text_buffer_get_insert(ed->buffer));
    gchar *msg = g_strdup_printf("  줄 %d, 칸 %d   |   전체 %d줄   |   %s",
                                 gtk_text_iter_get_line(&it) + 1,
                                 gtk_text_iter_get_line_offset(&it) + 1,
                                 gtk_text_buffer_get_line_count(ed->buffer),
                                 ed->filename ? ed->filename : "(새 문서)");
    gtk_statusbar_pop(GTK_STATUSBAR(ed->status), 0);
    gtk_statusbar_push(GTK_STATUSBAR(ed->status), 0, msg);
    g_free(msg);
}

static void on_modified_changed(GtkTextBuffer *buf, Editor *ed) { (void)buf; update_title(ed); }
static void on_buffer_changed(GtkTextBuffer *buf, Editor *ed)   { (void)buf; update_status(ed); }

static void on_mark_set(GtkTextBuffer *buf, GtkTextIter *it, GtkTextMark *mark, Editor *ed)
{
    (void)it;
    if (mark == gtk_text_buffer_get_insert(buf))
        update_status(ed);
}

static void show_error(Editor *ed, const char *fmt, const char *detail)
{
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(ed->window), GTK_DIALOG_MODAL,
                                          GTK_MESSAGE_ERROR, GTK_BUTTONS_OK, fmt, detail);
    gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
}

/* ------------------------------------------------------------------ */
/* 파일 입출력                                                         */
/* ------------------------------------------------------------------ */
static gboolean load_file(Editor *ed, const char *path)
{
    gchar *contents = NULL;
    gsize len = 0;
    GError *err = NULL;

    if (!g_file_get_contents(path, &contents, &len, &err)) {
        show_error(ed, "파일을 열 수 없습니다:\n%s", err->message);
        g_error_free(err);
        return FALSE;
    }
    if (!g_utf8_validate(contents, len, NULL)) {          /* UTF-8 이 아니면 로케일 인코딩 시도 */
        gchar *conv = g_locale_to_utf8(contents, len, NULL, NULL, NULL);
        if (!conv) {
            show_error(ed, "텍스트 파일이 아니거나 지원하지 않는 인코딩입니다:\n%s", path);
            g_free(contents);
            return FALSE;
        }
        g_free(contents);
        contents = conv;
        len = strlen(conv);
    }

    gtk_text_buffer_set_text(ed->buffer, contents, len);
    g_free(contents);

    GtkTextIter start;
    gtk_text_buffer_get_start_iter(ed->buffer, &start);
    gtk_text_buffer_place_cursor(ed->buffer, &start);
    gtk_text_buffer_set_modified(ed->buffer, FALSE);

    g_free(ed->filename);
    ed->filename = g_strdup(path);
    update_title(ed);
    update_status(ed);
    return TRUE;
}

static gboolean save_to(Editor *ed, const char *path)
{
    GtkTextIter s, e;
    GError *err = NULL;

    gtk_text_buffer_get_bounds(ed->buffer, &s, &e);
    gchar *text = gtk_text_buffer_get_text(ed->buffer, &s, &e, FALSE);
    gboolean ok = g_file_set_contents(path, text, -1, &err);   /* 임시 파일에 쓰고 rename: 원자적 저장 */
    g_free(text);
    if (!ok) {
        show_error(ed, "저장하지 못했습니다:\n%s", err->message);
        g_error_free(err);
        return FALSE;
    }
    if (ed->filename != path) {
        g_free(ed->filename);
        ed->filename = g_strdup(path);
    }
    gtk_text_buffer_set_modified(ed->buffer, FALSE);
    update_title(ed);
    update_status(ed);
    return TRUE;
}

static gboolean save_as(Editor *ed)
{
    GtkWidget *d = gtk_file_chooser_dialog_new("다른 이름으로 저장", GTK_WINDOW(ed->window),
                                               GTK_FILE_CHOOSER_ACTION_SAVE,
                                               "취소", GTK_RESPONSE_CANCEL,
                                               "저장", GTK_RESPONSE_ACCEPT, NULL);
    gtk_file_chooser_set_do_overwrite_confirmation(GTK_FILE_CHOOSER(d), TRUE);
    if (ed->filename)
        gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(d), ed->filename);
    else
        gtk_file_chooser_set_current_name(GTK_FILE_CHOOSER(d), "untitled.txt");

    gboolean saved = FALSE;
    if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
        char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
        saved = save_to(ed, path);
        g_free(path);
    }
    gtk_widget_destroy(d);
    return saved;
}

static gboolean save(Editor *ed)
{
    return ed->filename ? save_to(ed, ed->filename) : save_as(ed);
}

/* 저장하지 않은 변경이 있으면 물어본다. 계속 진행해도 되면 TRUE */
static gboolean maybe_save(Editor *ed)
{
    if (!gtk_text_buffer_get_modified(ed->buffer))
        return TRUE;

    gchar *base = ed->filename ? g_path_get_basename(ed->filename) : g_strdup("제목 없음");
    GtkWidget *d = gtk_message_dialog_new(GTK_WINDOW(ed->window), GTK_DIALOG_MODAL,
                                          GTK_MESSAGE_WARNING, GTK_BUTTONS_NONE,
                                          "'%s' 의 변경 내용을 저장하시겠습니까?", base);
    gtk_message_dialog_format_secondary_text(GTK_MESSAGE_DIALOG(d),
                                             "저장하지 않으면 변경 내용이 사라집니다.");
    gtk_dialog_add_buttons(GTK_DIALOG(d),
                           "저장 안 함", GTK_RESPONSE_REJECT,
                           "취소", GTK_RESPONSE_CANCEL,
                           "저장", GTK_RESPONSE_ACCEPT, NULL);
    gtk_dialog_set_default_response(GTK_DIALOG(d), GTK_RESPONSE_ACCEPT);
    int r = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    g_free(base);

    if (r == GTK_RESPONSE_ACCEPT) return save(ed);
    return r == GTK_RESPONSE_REJECT;               /* 취소/창 닫기 → FALSE */
}

/* ------------------------------------------------------------------ */
/* 메뉴 콜백                                                           */
/* ------------------------------------------------------------------ */
static void on_new(GtkMenuItem *item, Editor *ed)
{
    (void)item;
    if (!maybe_save(ed)) return;
    gtk_text_buffer_set_text(ed->buffer, "", -1);
    gtk_text_buffer_set_modified(ed->buffer, FALSE);
    g_free(ed->filename);
    ed->filename = NULL;
    update_title(ed);
    update_status(ed);
}

static void on_open(GtkMenuItem *item, Editor *ed)
{
    (void)item;
    if (!maybe_save(ed)) return;
    GtkWidget *d = gtk_file_chooser_dialog_new("파일 열기", GTK_WINDOW(ed->window),
                                               GTK_FILE_CHOOSER_ACTION_OPEN,
                                               "취소", GTK_RESPONSE_CANCEL,
                                               "열기", GTK_RESPONSE_ACCEPT, NULL);
    GtkFileFilter *txt = gtk_file_filter_new();
    gtk_file_filter_set_name(txt, "텍스트 파일");
    gtk_file_filter_add_mime_type(txt, "text/*");
    GtkFileFilter *all = gtk_file_filter_new();
    gtk_file_filter_set_name(all, "모든 파일");
    gtk_file_filter_add_pattern(all, "*");
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), txt);
    gtk_file_chooser_add_filter(GTK_FILE_CHOOSER(d), all);

    if (gtk_dialog_run(GTK_DIALOG(d)) == GTK_RESPONSE_ACCEPT) {
        char *path = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(d));
        gtk_widget_destroy(d);
        load_file(ed, path);
        g_free(path);
        return;
    }
    gtk_widget_destroy(d);
}

static void on_save(GtkMenuItem *item, Editor *ed)    { (void)item; save(ed); }
static void on_save_as(GtkMenuItem *item, Editor *ed) { (void)item; save_as(ed); }

static void on_quit(GtkMenuItem *item, Editor *ed)
{
    (void)item;
    if (maybe_save(ed))
        gtk_widget_destroy(ed->window);
}

/* 창의 X 버튼: TRUE 를 반환하면 닫기를 취소 */
static gboolean on_delete_event(GtkWidget *w, GdkEvent *ev, Editor *ed)
{
    (void)w; (void)ev;
    return !maybe_save(ed);
}

static void on_cut(GtkMenuItem *i, Editor *ed)
{
    (void)i;
    gtk_text_buffer_cut_clipboard(ed->buffer, gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), TRUE);
}

static void on_copy(GtkMenuItem *i, Editor *ed)
{
    (void)i;
    gtk_text_buffer_copy_clipboard(ed->buffer, gtk_clipboard_get(GDK_SELECTION_CLIPBOARD));
}

static void on_paste(GtkMenuItem *i, Editor *ed)
{
    (void)i;
    gtk_text_buffer_paste_clipboard(ed->buffer, gtk_clipboard_get(GDK_SELECTION_CLIPBOARD), NULL, TRUE);
}

static void on_select_all(GtkMenuItem *i, Editor *ed)
{
    (void)i;
    GtkTextIter s, e;
    gtk_text_buffer_get_bounds(ed->buffer, &s, &e);
    gtk_text_buffer_select_range(ed->buffer, &s, &e);
}

static void on_wrap_toggled(GtkCheckMenuItem *item, Editor *ed)
{
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(ed->view),
                                gtk_check_menu_item_get_active(item) ? GTK_WRAP_WORD_CHAR : GTK_WRAP_NONE);
}

static void on_mono_toggled(GtkCheckMenuItem *item, Editor *ed)
{
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(ed->view), gtk_check_menu_item_get_active(item));
}

static void on_about(GtkMenuItem *i, Editor *ed)
{
    (void)i;
    gtk_show_about_dialog(GTK_WINDOW(ed->window),
                          "program-name", "Lab3 Editor",
                          "version", "1.0",
                          "comments", "GTK+3 로 만든 간단한 텍스트 편집기 (실습 3, 과제 9)",
                          NULL);
}

/* ------------------------------------------------------------------ */
/* 찾기                                                                */
/* ------------------------------------------------------------------ */
static void on_find(GtkMenuItem *i, Editor *ed)
{
    (void)i;
    gtk_search_bar_set_search_mode(GTK_SEARCH_BAR(ed->search_bar), TRUE);
    gtk_widget_grab_focus(ed->search_entry);
}

/* 커서(선택 영역 끝) 다음부터 검색, 없으면 문서 처음부터 다시 검색 */
static void find_next(GtkEntry *entry, Editor *ed)
{
    const char *needle = gtk_entry_get_text(entry);
    if (*needle == '\0') return;

    GtkTextIter start, ms, me, sel_s, sel_e;
    if (gtk_text_buffer_get_selection_bounds(ed->buffer, &sel_s, &sel_e))
        start = sel_e;
    else
        gtk_text_buffer_get_iter_at_mark(ed->buffer, &start, gtk_text_buffer_get_insert(ed->buffer));

    GtkTextSearchFlags flags = GTK_TEXT_SEARCH_TEXT_ONLY | GTK_TEXT_SEARCH_CASE_INSENSITIVE;
    gboolean found = gtk_text_iter_forward_search(&start, needle, flags, &ms, &me, NULL);
    if (!found) {
        gtk_text_buffer_get_start_iter(ed->buffer, &start);
        found = gtk_text_iter_forward_search(&start, needle, flags, &ms, &me, NULL);
    }
    if (found) {
        gtk_text_buffer_select_range(ed->buffer, &ms, &me);
        gtk_text_view_scroll_to_mark(GTK_TEXT_VIEW(ed->view), gtk_text_buffer_get_insert(ed->buffer),
                                     0.1, FALSE, 0, 0);
    } else {
        gtk_statusbar_pop(GTK_STATUSBAR(ed->status), 0);
        gtk_statusbar_push(GTK_STATUSBAR(ed->status), 0, "  찾는 문자열이 없습니다.");
    }
}

/* ------------------------------------------------------------------ */
/* UI 구성                                                             */
/* ------------------------------------------------------------------ */
static GtkWidget *add_item(GtkWidget *menu, const char *label, GCallback cb, Editor *ed,
                           GtkAccelGroup *accel, guint key, GdkModifierType mods)
{
    GtkWidget *item = gtk_menu_item_new_with_mnemonic(label);
    gtk_menu_shell_append(GTK_MENU_SHELL(menu), item);
    if (cb) g_signal_connect(item, "activate", cb, ed);
    if (key) gtk_widget_add_accelerator(item, "activate", accel, key, mods, GTK_ACCEL_VISIBLE);
    return item;
}

static GtkWidget *add_menu(GtkWidget *menubar, const char *label)
{
    GtkWidget *top = gtk_menu_item_new_with_mnemonic(label);
    GtkWidget *menu = gtk_menu_new();
    gtk_menu_item_set_submenu(GTK_MENU_ITEM(top), menu);
    gtk_menu_shell_append(GTK_MENU_SHELL(menubar), top);
    return menu;
}

static GtkWidget *build_menubar(Editor *ed, GtkAccelGroup *accel)
{
    GtkWidget *bar = gtk_menu_bar_new();
    const GdkModifierType C = GDK_CONTROL_MASK, CS = GDK_CONTROL_MASK | GDK_SHIFT_MASK;

    GtkWidget *file = add_menu(bar, "파일(_F)");
    add_item(file, "새로 만들기(_N)", G_CALLBACK(on_new), ed, accel, GDK_KEY_n, C);
    add_item(file, "열기(_O)...", G_CALLBACK(on_open), ed, accel, GDK_KEY_o, C);
    add_item(file, "저장(_S)", G_CALLBACK(on_save), ed, accel, GDK_KEY_s, C);
    add_item(file, "다른 이름으로 저장(_A)...", G_CALLBACK(on_save_as), ed, accel, GDK_KEY_s, CS);
    gtk_menu_shell_append(GTK_MENU_SHELL(file), gtk_separator_menu_item_new());
    add_item(file, "종료(_Q)", G_CALLBACK(on_quit), ed, accel, GDK_KEY_q, C);

    GtkWidget *edit = add_menu(bar, "편집(_E)");
    add_item(edit, "잘라내기(_T)", G_CALLBACK(on_cut), ed, accel, GDK_KEY_x, C);
    add_item(edit, "복사(_C)", G_CALLBACK(on_copy), ed, accel, GDK_KEY_c, C);
    add_item(edit, "붙여넣기(_P)", G_CALLBACK(on_paste), ed, accel, GDK_KEY_v, C);
    add_item(edit, "모두 선택(_A)", G_CALLBACK(on_select_all), ed, accel, GDK_KEY_a, C);
    gtk_menu_shell_append(GTK_MENU_SHELL(edit), gtk_separator_menu_item_new());
    add_item(edit, "찾기(_F)...", G_CALLBACK(on_find), ed, accel, GDK_KEY_f, C);

    GtkWidget *view = add_menu(bar, "보기(_V)");
    ed->wrap_item = gtk_check_menu_item_new_with_mnemonic("자동 줄바꿈(_W)");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(ed->wrap_item), TRUE);
    g_signal_connect(ed->wrap_item, "toggled", G_CALLBACK(on_wrap_toggled), ed);
    gtk_menu_shell_append(GTK_MENU_SHELL(view), ed->wrap_item);
    GtkWidget *mono = gtk_check_menu_item_new_with_mnemonic("고정폭 글꼴(_M)");
    gtk_check_menu_item_set_active(GTK_CHECK_MENU_ITEM(mono), TRUE);
    g_signal_connect(mono, "toggled", G_CALLBACK(on_mono_toggled), ed);
    gtk_menu_shell_append(GTK_MENU_SHELL(view), mono);

    GtkWidget *help = add_menu(bar, "도움말(_H)");
    add_item(help, "정보(_A)", G_CALLBACK(on_about), ed, accel, 0, 0);

    return bar;
}

static void on_destroy(GtkWidget *w, Editor *ed)
{
    (void)w;
    g_signal_handlers_disconnect_by_data(ed->buffer, ed);   /* 해제된 ed 로 콜백이 오지 않도록 */
    g_free(ed->filename);
    g_free(ed);
}

static Editor *create_editor(GtkApplication *app)
{
    Editor *ed = g_new0(Editor, 1);

    ed->window = gtk_application_window_new(app);
    gtk_window_set_default_size(GTK_WINDOW(ed->window), 760, 540);
    g_signal_connect(ed->window, "delete-event", G_CALLBACK(on_delete_event), ed);
    g_signal_connect(ed->window, "destroy", G_CALLBACK(on_destroy), ed);

    GtkAccelGroup *accel = gtk_accel_group_new();
    gtk_window_add_accel_group(GTK_WINDOW(ed->window), accel);

    GtkWidget *vbox = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_container_add(GTK_CONTAINER(ed->window), vbox);

    /* 텍스트 영역 (메뉴 콜백이 ed->view 를 쓰므로 먼저 만든다) */
    ed->view = gtk_text_view_new();
    ed->buffer = gtk_text_view_get_buffer(GTK_TEXT_VIEW(ed->view));
    gtk_text_view_set_wrap_mode(GTK_TEXT_VIEW(ed->view), GTK_WRAP_WORD_CHAR);
    gtk_text_view_set_monospace(GTK_TEXT_VIEW(ed->view), TRUE);
    gtk_text_view_set_left_margin(GTK_TEXT_VIEW(ed->view), 6);
    gtk_text_view_set_right_margin(GTK_TEXT_VIEW(ed->view), 6);

    gtk_box_pack_start(GTK_BOX(vbox), build_menubar(ed, accel), FALSE, FALSE, 0);

    /* 검색 바 */
    ed->search_bar = gtk_search_bar_new();
    ed->search_entry = gtk_search_entry_new();
    gtk_entry_set_placeholder_text(GTK_ENTRY(ed->search_entry), "찾을 내용 입력 후 Enter (다음 찾기)");
    gtk_widget_set_size_request(ed->search_entry, 320, -1);
    gtk_container_add(GTK_CONTAINER(ed->search_bar), ed->search_entry);
    gtk_search_bar_connect_entry(GTK_SEARCH_BAR(ed->search_bar), GTK_ENTRY(ed->search_entry));
    gtk_search_bar_set_show_close_button(GTK_SEARCH_BAR(ed->search_bar), TRUE);
    g_signal_connect(ed->search_entry, "activate", G_CALLBACK(find_next), ed);
    gtk_box_pack_start(GTK_BOX(vbox), ed->search_bar, FALSE, FALSE, 0);

    GtkWidget *sw = gtk_scrolled_window_new(NULL, NULL);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(sw), GTK_POLICY_AUTOMATIC, GTK_POLICY_AUTOMATIC);
    gtk_container_add(GTK_CONTAINER(sw), ed->view);
    gtk_box_pack_start(GTK_BOX(vbox), sw, TRUE, TRUE, 0);

    ed->status = gtk_statusbar_new();
    gtk_box_pack_end(GTK_BOX(vbox), ed->status, FALSE, FALSE, 0);

    g_signal_connect(ed->buffer, "modified-changed", G_CALLBACK(on_modified_changed), ed);
    g_signal_connect(ed->buffer, "changed", G_CALLBACK(on_buffer_changed), ed);
    g_signal_connect(ed->buffer, "mark-set", G_CALLBACK(on_mark_set), ed);

    update_title(ed);
    update_status(ed);
    gtk_widget_show_all(ed->window);
    gtk_widget_grab_focus(ed->view);
    return ed;
}

static void activate(GtkApplication *app, gpointer data)
{
    (void)data;
    create_editor(app);
}

/* ./editor a.txt b.txt  → 파일마다 창을 하나씩 연다 */
static void open_files(GApplication *app, GFile **files, gint n, const gchar *hint, gpointer data)
{
    (void)hint; (void)data;
    for (gint i = 0; i < n; i++) {
        Editor *ed = create_editor(GTK_APPLICATION(app));
        char *path = g_file_get_path(files[i]);
        if (!path) continue;
        if (g_file_test(path, G_FILE_TEST_EXISTS)) {
            load_file(ed, path);
        } else {                         /* 없는 파일이면 그 이름으로 새 문서 */
            ed->filename = g_strdup(path);
            update_title(ed);
            update_status(ed);
        }
        g_free(path);
    }
}

int main(int argc, char *argv[])
{
    GtkApplication *app = gtk_application_new("kr.ac.lab3.editor", APP_FLAGS | G_APPLICATION_NON_UNIQUE);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    g_signal_connect(app, "open", G_CALLBACK(open_files), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
