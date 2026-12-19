#ifndef NHEX_INFORMATION_H
#define NHEX_INFORMATION_H

static const char *const help_lines[][3] = {
    {"Navigation\tCursor", "导航\t光标移动", "Navigation\tCurseur"},
    {"Arrows\tMove cursor", "方向键\t移动光标", "Flèches\tDéplacer le curseur"},
    {"Shift+Up/Dn\tPage up/down", "Shift+上下\t翻页", "Maj+Haut/Bas\tPage précédente/suivante"},
    {"Ctrl+Left\tRow start", "Ctrl+左\t行首", "Ctrl+Gauche\tDébut de ligne"},
    {"Ctrl+Right\tRow end", "Ctrl+右\t行尾", "Ctrl+Droite\tFin de ligne"},
    {"Editing\tBytes", "编辑\t字节", "Édition\tOctets"},
    {"Tab\tHEX / ASCII", "Tab\t切换 HEX / ASCII", "Tab\tHEX / ASCII"},
    {"0-9 A-F\tEnter hex digit", "0-9 A-F\t输入十六进制数", "0-9 A-F\tSaisir un chiffre hexa"},
    {"ASCII\tPrintable bytes 20–7E", "ASCII\t可打印字符 20–7E", "ASCII\tOctets imprimables 20–7E"},
    {"Ctrl / Shift\tTap once, twice to cancel", "Ctrl / Shift\t点按生效，再按取消", "Ctrl / Maj\tAppuyer, répéter pour annuler"},
    {"Ctrl+Shift\tCaps Lock", "Ctrl+Shift\t大写锁定", "Ctrl+Maj\tVerrouillage majuscules"},
    {"?! / Catalog\tASCII symbols", "?! / Catalog\tASCII 符号", "?! / Catalogue\tSymboles ASCII"},
    {"Ctrl+Space\tUnderscore", "Ctrl+空格\t下划线", "Ctrl+Espace\tTiret bas"},
    {"Ctrl+×\tDouble quote", "Ctrl+×\t双引号", "Ctrl+×\tGuillemet double"},
    {"Hold arrows\tRepeat movement", "长按方向键\t连续移动", "Maintenir flèches\tDéplacement continu"},
    {"Files\tFile actions", "文件\t文件操作", "Fichiers\tActions sur les fichiers"},
    {"Ctrl+N\tCreate file", "Ctrl+N\t新建文件", "Ctrl+N\tCréer un fichier"},
    {"Ctrl+E\tExtend size", "Ctrl+E\t扩展文件", "Ctrl+E\tAgrandir le fichier"},
    {"Ctrl+O\tOpen: browse or path", "Ctrl+O\t打开（浏览/路径）", "Ctrl+O\tOuvrir : parcourir / chemin"},
    {"Ctrl+S\tSave and keep editing", "Ctrl+S\t保存并继续编辑", "Ctrl+S\tEnregistrer sans fermer"},
    {"Ctrl+Shift+S\tSave As", "Ctrl+Shift+S\t另存为", "Ctrl+Maj+S\tEnregistrer sous"},
    {"Ctrl+R\tReload", "Ctrl+R\t重新载入", "Ctrl+R\tRecharger"},
    {"Ctrl+G\tGo To offset", "Ctrl+G\t跳转到偏移", "Ctrl+G\tAller à un décalage"},
    {"Menu\tHelp / About", "Menu\t帮助/关于", "Menu\tAide / À propos"},
    {"Menu > File\tFile actions / associations", "Menu > 文件\t文件操作 / 关联", "Menu > Fichier\tActions / associations"},
    {"Esc\tClose and return home", "Esc\t关闭文件并返回主页", "Esc\tFermer et revenir à l’accueil"},
    {"Esc\tExit if opened by the OS", "Esc\t系统打开的文件直接退出", "Esc\tQuitter si ouvert par le système"},
    {"Esc at home\tExit", "主页按 Esc\t退出", "Échap à l'accueil\tQuitter"},
};

static void show_information_pages(Ui *ui, bool about) {
    if (!ui || !ui->initialized) return;
    ui_information(UI_PROGRAM,
                   ui_text("Native byte-oriented hex editor", "原生十六进制编辑器", "Éditeur hexadécimal natif"),
                   help_lines, sizeof(help_lines) / sizeof(help_lines[0]),
                   "GPL-3.0-or-later", about);
}

#endif
