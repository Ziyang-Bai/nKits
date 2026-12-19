#ifndef NEDIT_INFORMATION_H
#define NEDIT_INFORMATION_H

static const char *const help_lines[][3] = {
    {"Arrows\tMove cursor", "方向键\t移动光标", "Flèches\tDéplacer le curseur"},
    {"Shift+Arrows\tSelect text", "Shift+方向键\t扩展选区", "Maj+Flèches\tSélectionner"},
    {"Ctrl+A\tSelect all", "Ctrl+A\t全选", "Ctrl+A\tTout sélectionner"},
    {"Ctrl+C/X/V\tCopy, cut, paste", "Ctrl+C/X/V\t复制、剪切、粘贴", "Ctrl+C/X/V\tCopier, couper, coller"},
    {"Ctrl+Shift+C\tSend selection to system", "Ctrl+Shift+C\t发送选区到系统", "Ctrl+Maj+C\tEnvoyer la sélection"},
    {"nConfig\tEnable system Pinyin", "nConfig\t启用系统拼音", "nConfig\tActiver le pinyin système"},
    {"Ctrl+Shift+V\tClipboard history", "Ctrl+Shift+V\t剪贴板历史", "Ctrl+Maj+V\tHistorique du presse-papiers"},
    {"System Ctrl+C/X\tAdd text to history", "系统 Ctrl+C/X\t文字加入历史", "Système Ctrl+C/X\tAjouter à l'historique"},
    {"System Ctrl+V\tPaste sent text", "系统 Ctrl+V\t粘贴发送的文字", "Système Ctrl+V\tColler le texte envoyé"},
    {"vv then Flag\tPreview in Chinese mode", "vv 再 Flag\t中文模式下预览", "vv puis Flag\tAperçu en chinois"},
    {"Up / Down\tChoose history item", "上/下\t选择历史记录", "Haut/Bas\tChoisir un texte"},
    {"Left / Right\tPage through preview", "左/右\t翻页预览", "Gauche/Droite\tParcourir l'aperçu"},
    {"Enter / Del\tPaste / delete item", "Enter / Del\t粘贴 / 删除此条", "Entrée / Suppr\tColler / supprimer"},
    {"Ctrl+Del\tClear history in preview", "Ctrl+Del\t预览时清空历史", "Ctrl+Suppr\tVider l'historique"},
    {"nConfig\tPersonal phrases", "nConfig\t个人词库", "nConfig\tExpressions personnelles"},
    {"Ctrl+9/3\tPage up/down", "Ctrl+9/3\t向上/向下翻页", "Ctrl+9/3\tPage précédente/suivante"},
    {"Ctrl+Left/Rt\tRow start/end", "Ctrl+左右\t行首/行尾", "Ctrl+Gauche/Droite\tDébut/fin de ligne"},
    {"Ctrl+Up/Down\tDocument start/end", "Ctrl+上下\t文首/文尾", "Ctrl+Haut/Bas\tDébut/fin du document"},
    {"Ctrl+Shift\tCaps Lock", "Ctrl+Shift\t大写锁定", "Ctrl+Maj\tVerrouillage majuscules"},
    {"Ctrl / Shift\tTap once, twice to cancel", "Ctrl / Shift\t点按生效，再按取消", "Ctrl / Maj\tAppuyer, répéter pour annuler"},
    {"Hold\tRepeat arrows and Del", "长按\t方向键、Del 连发", "Maintenir\tRépéter les flèches et Suppr"},
    {"Enter\tNew line", "Enter\t换行", "Entrée\tNouvelle ligne"},
    {"Tab\t4 spaces", "Tab\t4 个空格", "Tab\t4 espaces"},
    {"Del\tBackspace", "Del\t删除前字", "Suppr\tEffacer avant"},
    {"Ctrl+Del\tDelete next", "Ctrl+Del\t删除后字", "Ctrl+Suppr\tEffacer après"},
    {"Shift+Space\tHalf / full width", "Shift+空格\t半角 / 全角", "Maj+Espace\tDemi / pleine chasse"},
    {"?!\tEnglish / Chinese punctuation", "?!\t随输入法切换中英文标点", "?!\tPonctuation anglaise / chinoise"},
    {"Pi\tConstants", "π\t常数", "Pi\tConstantes"},
    {"Ctrl+Catalog\tCharacter table", "Ctrl+Catalog\t字符表", "Ctrl+Catalogue\tTable de caractères"},
    {"Ctrl+=\tRelations", "Ctrl+=\t关系符号", "Ctrl+=\tRelations"},
    {"Ctrl+( / )\t[] / {}", "Ctrl+( / )\t[] / {}", "Ctrl+( / )\t[] / {}"},
    {"Ctrl+Space\tUnderscore", "Ctrl+空格\t下划线", "Ctrl+Espace\tTiret bas"},
    {"Ctrl+×\tDouble quote", "Ctrl+×\t双引号", "Ctrl+×\tGuillemet double"},
    {"Trig\tTrigonometry", "Trig\t三角函数", "Trig\tTrigonométrie"},
    {"x^2\tSquared", "x^2\t平方", "x^2\tCarré"},
    {"Ctrl+x^2\tRoot", "Ctrl+x^2\t根号", "Ctrl+x^2\tRacine"},
    {"Ctrl+N\tCreate file", "Ctrl+N\t新建文件", "Ctrl+N\tCréer un fichier"},
    {"Ctrl+O\tOpen", "Ctrl+O\t打开文件", "Ctrl+O\tOuvrir"},
    {"Ctrl+S\tSave and keep editing", "Ctrl+S\t保存并继续编辑", "Ctrl+S\tEnregistrer sans fermer"},
    {"Ctrl+Shift+S\tSave As, return home", "Ctrl+Shift+S\t另存后返回主页", "Ctrl+Maj+S\tEnreg. sous, puis accueil"},
    {"Ctrl+R\tReload", "Ctrl+R\t重新载入", "Ctrl+R\tRecharger"},
    {"Ctrl+G\tGo To Line", "Ctrl+G\t跳转到行", "Ctrl+G\tAller à la ligne"},
    {"Flag\tNext input method", "Flag\t切换输入法", "Flag\tMéthode de saisie suivante"},
    {"Menu\tActions / Settings", "Menu\t操作/设置", "Menu\tActions / Réglages"},
    {"Menu\tEncoding", "Menu\t编码", "Menu\tEncodage"},
    {"Esc\tClose and return home", "Esc\t关闭文件并返回主页", "Esc\tFermer et revenir à l’accueil"},
    {"Esc\tExit if opened by the OS", "Esc\t系统打开的文件直接退出", "Esc\tQuitter si ouvert par le système"},
    {"Esc at home\tExit", "主页按 Esc\t退出", "Échap à l'accueil\tQuitter"},
};

static void show_information(Ui *ui, bool about) {
    if (!ui || !ui->initialized) return;
    ui_information(UI_PROGRAM,
                   ui_text("Native plain-text editor", "原生纯文本编辑器", "Éditeur de texte natif"),
                   help_lines, sizeof(help_lines) / sizeof(help_lines[0]),
                   "GPL-3.0-or-later", about);
}

#endif
