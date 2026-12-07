/*
 * 과제 8-1. GTK+3 기초: 윈도우, 버튼, 시그널 핸들러
 *
 *  GtkApplication -> "activate" 시그널에서 창 생성
 *  버튼의 "clicked" 시그널에 콜백을 연결하여 클릭 횟수를 레이블에 표시
 *
 * 빌드: gcc gtk_hello.c -o gtk_hello $(pkg-config --cflags --libs gtk+-3.0)
 */
#include <gtk/gtk.h>

#if GLIB_CHECK_VERSION(2, 74, 0)
#define APP_FLAGS G_APPLICATION_DEFAULT_FLAGS
#else
#define APP_FLAGS G_APPLICATION_FLAGS_NONE
#endif

static int clicks;

static void on_clicked(GtkButton *button, gpointer user_data)
{
    GtkLabel *label = GTK_LABEL(user_data);
    char text[64];
    (void)button;
    clicks++;
    g_snprintf(text, sizeof text, "버튼을 %d번 눌렀습니다.", clicks);
    gtk_label_set_text(label, text);
    g_print("clicked %d\n", clicks);
}

static void activate(GtkApplication *app, gpointer user_data)
{
    (void)user_data;
    GtkWidget *window = gtk_application_window_new(app);
    gtk_window_set_title(GTK_WINDOW(window), "Hello GTK");
    gtk_window_set_default_size(GTK_WINDOW(window), 300, 120);
    gtk_container_set_border_width(GTK_CONTAINER(window), 12);

    GtkWidget *box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 8);
    gtk_container_add(GTK_CONTAINER(window), box);

    GtkWidget *label = gtk_label_new("Hello, GTK+!");
    GtkWidget *button = gtk_button_new_with_label("눌러 보세요");
    GtkWidget *quit = gtk_button_new_with_label("종료");

    g_signal_connect(button, "clicked", G_CALLBACK(on_clicked), label);
    g_signal_connect_swapped(quit, "clicked", G_CALLBACK(gtk_widget_destroy), window);

    gtk_box_pack_start(GTK_BOX(box), label, TRUE, TRUE, 0);
    gtk_box_pack_start(GTK_BOX(box), button, FALSE, FALSE, 0);
    gtk_box_pack_start(GTK_BOX(box), quit, FALSE, FALSE, 0);

    gtk_widget_show_all(window);
}

int main(int argc, char *argv[])
{
    GtkApplication *app = gtk_application_new("kr.ac.lab3.hello", APP_FLAGS);
    g_signal_connect(app, "activate", G_CALLBACK(activate), NULL);
    int status = g_application_run(G_APPLICATION(app), argc, argv);
    g_object_unref(app);
    return status;
}
