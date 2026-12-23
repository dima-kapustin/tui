#include "Translations.h"

#include <tui++/Messages.h>

#include <string_view>

using namespace tui;

namespace tui::demo {

void install_translations() {
  struct Translation {
    std::string_view key;
    std::string_view de;
    std::string_view fr;
    std::string_view ru;
    std::string_view zh; // Simplified Chinese
  };

  static constexpr Translation translations[] = {
    // The menu bar and its rows.
    { "File", "Datei", "Fichier", "Файл", "文件" },
    { "Edit", "Bearbeiten", "Édition", "Правка", "编辑" },
    { "View", "Ansicht", "Affichage", "Вид", "视图" },
    { "Dialogs", "Dialoge", "Dialogues", "Диалоги", "对话框" },
    { "Color", "Farbe", "Couleur", "Цвет", "颜色" },
    { "Dialog...", "Dialog...", "Dialogue...", "Диалог...", "对话框..." },
    { "Popup...", "Pop-up...", "Fenêtre contextuelle...", "Всплывающее окно...", "弹出窗口..." },
    { "Language", "Sprache", "Langue", "Язык", "语言" },
    { "Look and Feel", "Erscheinungsbild", "Apparence", "Внешний вид", "外观" },
    { "Text", "Text", "Texte", "Текст", "文本" },
    { "Sixel", "Sixel", "Sixel", "Sixel", "Sixel" },
    { "Open...", "Öffnen...", "Ouvrir...", "Открыть...", "打开..." },
    { "Exit", "Beenden", "Quitter", "Выход", "退出" },
    { "Quit", "Beenden", "Quitter", "Выход", "退出" },
    { "Word wrap", "Zeilenumbruch", "Retour à la ligne", "Перенос по словам", "自动换行" },
    { "Density", "Dichte", "Densité", "Плотность", "密度" },
    { "Compact", "Kompakt", "Compact", "Компактный", "紧凑" },
    { "Comfortable", "Komfortabel", "Confortable", "Удобный", "舒适" },
    { "Roomier", "Geräumig", "Spacieux", "Просторный", "宽松" },
    { "Modal Dialog...", "Modaler Dialog...", "Dialogue modal...", "Модальный диалог...", "模态对话框..." },
    { "Modeless Dialog...", "Nichtmodaler Dialog...", "Dialogue non modal...", "Не модальный диалог...", "非模态对话框..." },

    // The controls on the widget panel.
    { "Bold", "Fett", "Gras", "Полужирный", "粗体" },
    { "Italic", "Kursiv", "Italique", "Курсив", "斜体" },
    { "Underline", "Unterstrichen", "Souligné", "Подчёркнутый", "下划线" },
    { "Align Left", "Linksbündig", "Aligné à gauche", "По левому краю", "左对齐" },
    { "Align Center", "Zentriert", "Centré", "По центру", "居中" },
    { "Align Right", "Rechtsbündig", "Aligné à droite", "По правому краю", "右对齐" },
    { "Snap to grid", "Am Raster ausrichten", "Aimantation à la grille", "Привязать к сетке", "对齐网格" },
    { "Show guides", "Hilfslinien anzeigen", "Afficher les repères", "Показывать направляющие", "显示参考线" },
    { "Reset", "Zurücksetzen", "Réinitialiser", "Сбросить", "重置" },

    // The fade and text effect pages.
    { "Fade in", "Einblenden", "Apparition", "Проявление", "淡入" },
    { "Fade out", "Ausblenden", "Disparition", "Исчезновение", "淡出" },
    { "Cross-fade", "Überblenden", "Fondu enchaîné", "Перекрёстное затухание", "交叉淡化" },
    { "Show base card", "Basiskarte anzeigen", "Afficher la carte de base", "Показать базовую карточку", "显示基础卡片" },
    { "Play", "Abspielen", "Lire", "Запустить", "播放" },

    // The standard text menu every text component carries.
    { "Undo", "Rückgängig", "Annuler", "Отменить", "撤销" },
    { "Redo", "Wiederholen", "Rétablir", "Повторить", "重做" },
    { "Cut", "Ausschneiden", "Couper", "Вырезать", "剪切" },
    { "Copy", "Kopieren", "Copier", "Копировать", "复制" },
    { "Paste", "Einfügen", "Coller", "Вставить", "粘贴" },
    { "Delete", "Löschen", "Supprimer", "Удалить", "删除" },
    { "Select All", "Alles auswählen", "Tout sélectionner", "Выделить всё", "全选" },
    { "Select Block", "Block auswählen", "Sélectionner le bloc", "Выделить блок", "选择块" },
    { "Copy Block", "Block kopieren", "Copier le bloc", "Копировать блок", "复制块" },
    { "Copy Context", "Kontext kopieren", "Copier le contexte", "Копировать контекст", "复制上下文" },
    { "Copy Selection", "Auswahl kopieren", "Copier la sélection", "Копировать выделение", "复制所选内容" },
    { "Copy Link", "Link kopieren", "Copier le lien", "Копировать ссылку", "复制链接" },
    { "Collapse", "Einklappen", "Réduire", "Свернуть", "折叠" },
    { "Expand", "Ausklappen", "Développer", "Развернуть", "展开" },

    // The dialog contents.
    { "The comment line:", "Die Kommentarzeile:", "La ligne de commentaire :", "Строка комментария:", "注释行：" },
    { "Click outside to flash.", "Außerhalb klicken zum Blinken.", "Cliquez en dehors pour clignoter.", "Щёлкните снаружи, чтобы мигнуть.", "点击外部即可闪烁。" },
    { "OK", "OK", "OK", "ОК", "确定" },
    { "Cancel", "Abbrechen", "Annuler", "Отмена", "取消" },
    { "Flash", "Blinken", "Clignoter", "Мигнуть", "闪烁" },
    { "The dialog and the frame stay live:",
      "Der Dialog und das Hauptfenster bleiben aktiv:",
      "Le dialogue et la fenêtre restent actifs :",
      "Диалог и главное окно остаются активными:",
      "对话框与主窗口保持活动：" },
    { "Close", "Schließen", "Fermer", "Закрыть", "关闭" },

    // The rows of the widget page's context menu.
    { "Select All in Comment", "Alles im Kommentar auswählen", "Tout sélectionner dans le commentaire", "Выделить всё в комментарии", "全选注释" },
    { "Clear Comment", "Kommentar löschen", "Effacer le commentaire", "Очистить комментарий", "清除注释" },
    { "Alignment", "Ausrichtung", "Alignement", "Выравнивание", "对齐" },

    // The widget page's headings.
    { "Bold, italic and underline (toggle button, check boxes):",
      "Fett, kursiv und unterstrichen (Umschalter, Kontrollkästchen):",
      "Gras, italique et souligné (bouton bascule, cases à cocher) :",
      "Полужирный, курсив и подчёркивание (кнопка-переключатель, флажки):",
      "粗体、斜体与下划线（切换按钮、复选框）：" },
    { "Alignment (radio buttons in one group):",
      "Ausrichtung (Optionsfelder einer Gruppe):",
      "Alignement (boutons radio d'un groupe) :",
      "Выравнивание (переключатели в одной группе):",
      "对齐（同组单选按钮）：" },
    { "Snapping (grouped check boxes):",
      "Einrasten (gruppierte Kontrollkästchen):",
      "Aimantation (cases à cocher groupées) :",
      "Привязка (сгруппированные флажки):",
      "吸附（分组复选框）：" },
    { "Combo boxes (editable lookup / dropdown):",
      "Kombinationsfelder (editierbare Suche / Dropdown):",
      "Listes déroulantes (recherche éditable / menu) :",
      "Комбинированные списки (поиск с вводом / раскрытие):",
      "组合框（可编辑查找 / 下拉）：" },
    { "Text field (caret, selection, clipboard, context menu):",
      "Textfeld (Cursor, Auswahl, Zwischenablage, Kontextmenü):",
      "Champ de texte (curseur, sélection, presse-papiers, menu contextuel) :",
      "Текстовое поле (курсор, выделение, буфер обмена, контекстное меню):",
      "文本框（光标、选择、剪贴板、上下文菜单）：" },
    { "Switch (rounded track) and a shadowed button:",
      "Schalter (runde Spur) und ein schattierter Knopf:",
      "Interrupteur (piste arrondie) et un bouton ombré :",
      "Переключатель (округлая дорожка) и кнопка с тенью:",
      "开关（圆角轨道）与带阴影的按钮：" },
    { "Modal and modeless dialogs:",
      "Modale und nichtmodale Dialoge:",
      "Dialogues modaux et non modaux :",
      "Модальные и немодальные диалоги:",
      "模态与非模态对话框：" },

    // The file chooser and its Open dialogs.
    { "Open File", "Datei öffnen", "Ouvrir un fichier", "Открыть файл", "打开文件" },
    { "Choose Folder", "Ordner wählen", "Choisir un dossier", "Выбрать папку", "选择文件夹" },
    { "Up", "Aufwärts", "Monter", "Вверх", "向上" },
    { "Path", "Pfad", "Chemin", "Путь", "路径" },
    { "Places", "Orte", "Lieux", "Места", "位置" },
    { "Files", "Dateien", "Fichiers", "Файлы", "文件" },
    { "All files", "Alle Dateien", "Tous les fichiers", "Все файлы", "所有文件" },
    { "Text files", "Textdateien", "Fichiers texte", "Текстовые файлы", "文本文件" },
    { "Markdown files", "Markdown-Dateien", "Fichiers Markdown", "Файлы Markdown", "Markdown 文件" },
    { "Image files", "Bilddateien", "Fichiers image", "Файлы изображений", "图片文件" },
    { "Sound files", "Audiodateien", "Fichiers audio", "Аудиофайлы", "音频文件" },
    { "Video files", "Videodateien", "Fichiers vidéo", "Видеофайлы", "视频文件" },
    { "Table view", "Tabellenansicht", "Vue tableau", "Табличный вид", "表格视图" },
    { "Name", "Name", "Nom", "Имя", "名称" },
    { "Size", "Größe", "Taille", "Размер", "大小" },
    { "Modified", "Geändert", "Modifié", "Изменён", "修改时间" },
    { "Last choice:", "Letzte Auswahl:", "Dernier choix :", "Последний выбор:", "上次选择：" },
    { "Open image", "Bild öffnen", "Ouvrir une image", "Открыть изображение", "打开图片" },
    { "Open Markdown file", "Markdown-Datei öffnen", "Ouvrir un fichier Markdown", "Открыть файл Markdown", "打开 Markdown 文件" },
    { "Open sound", "Ton öffnen", "Ouvrir un son", "Открыть звук", "打开声音" },
    { "Open text file", "Textdatei öffnen", "Ouvrir un fichier texte", "Открыть текстовый файл", "打开文本文件" },
    { "Open video", "Video öffnen", "Ouvrir une vidéo", "Открыть видео", "打开视频" },
  };

  for (auto &&translation : translations) {
    Messages::put("de", translation.key, translation.de);
    Messages::put("fr", translation.key, translation.fr);
    Messages::put("ru", translation.key, translation.ru);
    Messages::put("zh", translation.key, translation.zh);
  }
}

}
