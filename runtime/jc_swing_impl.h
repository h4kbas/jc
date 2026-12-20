/* W8 Swing components layered on the AWT peers and Java2D pipeline.
 * Included by jc_awt.c after jc_java2d_impl.h. */
#include "jc_swing_ops.h"

static int64_t awt_dispatch(int32_t op, int64_t o,
                            int64_t a0, int64_t a1, int64_t a2, int64_t a3,
                            int64_t a4, int64_t a5, int64_t a6, int64_t a7,
                            int64_t a8, int64_t a9, int64_t a10, int64_t a11,
                            int64_t a12, int64_t a13);

typedef struct swing_extra {
  int64_t border, contentPane, jmenuBar, layeredPane, glassPane, rootPane;
  int64_t toolTip, icon, model, viewport, view, left, right, tabs, tabTitles;
  int64_t popupMenu, listModel, tableModel, selectedIndices, buttonGroup, buttonModel;
  int64_t props, actionMap, inputMap, labelFor;
  int32_t doubleBuffered, autoscrolls, requestFocusEnabled, focusTraversal;
  int32_t borderPainted, focusPainted, contentAreaFilled, rolloverEnabled, rollover;
  int32_t opaqueSet, horizontalAlignment, verticalAlignment, htextPos, vtextPos;
  int32_t mnemonic, displayedMnemonic;
  int32_t min, max, value, majorTick, minorTick, paintTicks, paintLabels, paintTrack;
  int32_t inverted, snap, stringPainted, indeterminate;
  int32_t selected, pressed, armed, defaultClose;
  int32_t lineWrap, wrapStyleWord, maxRowCount, visibleRows, selectionMode, editableSet;
  int32_t rowHeight, autoResize, rowSelectionAllowed, selectedRow;
  int32_t dividerSize, dividerLocation, splitOrientation, continuousLayout, oneTouch;
  int32_t tabPlacement, selectedTab, hPolicy, vPolicy, wheelScrolling, floatable;
  int32_t fixedCellHeight, fixedCellWidth;
  int32_t posX, posY, viewW, viewH;
  float alignX, alignY;
  int64_t viewportBorder, stringText, document, tabEnabled, margin, accelerator, header, selectedElement, ui;
} swing_extra;

static swing_extra *sw_of(int64_t o) {
  awt_comp *c = comp_of(o);
  if (!c->swing) {
    c->swing = GC_MALLOC(sizeof(swing_extra));
    memset(c->swing, 0, sizeof(swing_extra));
    swing_extra *s = (swing_extra *)c->swing;
    s->horizontalAlignment = 0;
    s->verticalAlignment = 0;
    s->dividerSize = 10;
    s->rowHeight = 16;
    s->tabPlacement = 1;
    s->hPolicy = 20; /* JScrollPane.HORIZONTAL_SCROLLBAR_AS_NEEDED */
    s->vPolicy = 20;
    s->visibleRows = 8;
    s->alignX = 0.5f; s->alignY = 0.5f;
    s->maxRowCount = 8;
  }
  return (swing_extra *)c->swing;
}

static int sw_class_is(int64_t o, const char *name) {
  if (!o) return 0;
  for (jc_class *k = jc_class_of(o); k; k = k->super)
    if (k->name && strcmp(k->name, name) == 0) return 1;
  return 0;
}

static int sw_is_swing(int64_t o) {
  if (!o) return 0;
  for (jc_class *k = jc_class_of(o); k; k = k->super)
    if (k->name && strncmp(k->name, "javax/swing/", 12) == 0) return 1;
  return 0;
}

/* ------------------------------------------------------------- models */
typedef struct sw_list_model {
  int64_t items;
  int32_t selectedIndex;
  int64_t selectedItem;
  int64_t listeners;
} sw_list_model;

typedef struct sw_table_model {
  int64_t cols;
  int64_t rows;
} sw_table_model;

typedef struct sw_action_obj {
  int64_t values;
  int64_t listeners;
  int32_t enabled;
} sw_action_obj;

typedef struct sw_group_obj {
  int64_t buttons;
  int64_t selected;
} sw_group_obj;

typedef struct sw_button_model {
  int64_t owner;
  int64_t actionCommand;
  int64_t group;
  int64_t listeners;
  int32_t selected, pressed, armed, enabled, rollover;
} sw_button_model;

typedef struct sw_border_obj {
  int32_t i0, i1, i2, i3;
  int64_t x0, x1, x2, x3;
} sw_border_obj;

typedef struct sw_icon_obj {
  int64_t image, description;
  int32_t status;
} sw_icon_obj;

typedef struct sw_lse_obj {
  int32_t first, last, adjusting;
} sw_lse_obj;

static sw_list_model *sw_list_model_of(int64_t o) {
  sw_list_model *m = (sw_list_model *)state8(o, sizeof(sw_list_model));
  if (!m->items) m->items = new_list();
  if (m->selectedIndex == 0 && !m->selectedItem) m->selectedIndex = -1;
  return m;
}
static int64_t sw_list_ensure(int64_t o) {
  sw_list_model *m = sw_list_model_of(o);
  return m->items;
}

static sw_table_model *sw_table_model_of(int64_t o) {
  sw_table_model *m = (sw_table_model *)state8(o, sizeof(sw_table_model));
  if (!m->cols) m->cols = new_list();
  if (!m->rows) m->rows = new_list();
  return m;
}

static sw_action_obj *sw_action_of(int64_t o) {
  sw_action_obj *a = (sw_action_obj *)state8(o, sizeof(sw_action_obj));
  if (!a->values) a->values = new_map();
  if (!a->listeners) a->listeners = new_list();
  if (a->enabled == 0) {
    /* enabled defaults to true only after constructor; callers set it */
  }
  return a;
}

static sw_border_obj *sw_border_of(int64_t o) {
  return (sw_border_obj *)state8(o, sizeof(sw_border_obj));
}

static sw_icon_obj *sw_icon_of(int64_t o) {
  return (sw_icon_obj *)state8(o, sizeof(sw_icon_obj));
}

static sw_lse_obj *sw_lse_of(int64_t o) {
  return (sw_lse_obj *)state16(o, sizeof(sw_lse_obj));
}

static void sw_set_color(awt_graphics *g, int32_t argb) {
  if (!g) return;
  g->color = make_color(argb);
  g->paint = g->color;
}
static void sw_fill(awt_graphics *g, int32_t x, int32_t y, int32_t w, int32_t h, int32_t argb) {
  if (!g || w <= 0 || h <= 0) return;
  sw_set_color(g, argb);
  j2d_fill_rect_xy(g, (double)x, (double)y, (double)w, (double)h);
}
static void sw_frame(awt_graphics *g, int32_t x, int32_t y, int32_t w, int32_t h, int32_t argb) {
  if (!g || w <= 0 || h <= 0) return;
  sw_fill(g, x, y, w, 1, argb);
  sw_fill(g, x, y + h - 1, w, 1, argb);
  sw_fill(g, x, y, 1, h, argb);
  sw_fill(g, x + w - 1, y, 1, h, argb);
}
static void sw_text(awt_graphics *g, int64_t str, int32_t x, int32_t y,
                    int32_t argb, int64_t font) {
  if (!g || !str) return;
  int64_t oldfont = g->font;
  if (font) g->font = font;
  sw_set_color(g, argb);
  j2d_draw_string(g, str, (double)x, (double)y);
  g->font = oldfont;
}
static int64_t sw_obj_str(int64_t o) {
  if (!o) return S("");
  jc_class *k = jc_class_of(o);
  if (k && k->name && strcmp(k->name, "java/lang/String") == 0) return o;
  int64_t r = jc_obj_toString(o);
  return r ? r : S("");
}
static int32_t sw_text_w(int64_t font, int64_t str) {
  return str ? font_str_width(font, str) : 0;
}

/* ------------------------------------------------------------- events */
static void sw_fire_action(int64_t o, int64_t cmd) {
  int64_t c = comp_of(o)->actionCommand;
  if (!cmd) cmd = c ? c : comp_of(o)->text;
  if (!cmd) cmd = S("");
  int64_t ev = new_obj("java/awt/event/ActionEvent");
  awt_event *e = ev_of(ev);
  e->source = o; e->id = 1001; e->command = cmd; e->when = (int64_t)time(NULL) * 1000;
  jc_evt_init(ev, o);
  dispatch_event_obj(ev);
}
static void sw_fire_item(int64_t o, int32_t selected) {
  int64_t ev = new_obj("java/awt/event/ItemEvent");
  awt_event *e = ev_of(ev);
  e->source = o; e->id = 701; e->stateChange = selected ? 1 : 2;
  e->arg = comp_of(o)->text; e->arg2 = o;
  e->when = (int64_t)time(NULL) * 1000;
  jc_evt_init(ev, o);
  dispatch_event_obj(ev);
}
static void sw_fire_change(int64_t o) {
  int64_t ev = new_obj("javax/swing/event/ChangeEvent");
  jc_evt_init(ev, o);
  dispatch_listeners(o, "javax/swing/event/ChangeListener", "stateChanged",
                     "(Ljavax/swing/event/ChangeEvent;)V", ev);
}
static void sw_fire_selection(int64_t o, int32_t first, int32_t last, int32_t adjusting) {
  int64_t ev = new_obj("javax/swing/event/ListSelectionEvent");
  jc_evt_init(ev, o);
  sw_lse_obj *l = sw_lse_of(ev);
  l->first = first; l->last = last; l->adjusting = adjusting;
  dispatch_listeners(o, "javax/swing/event/ListSelectionListener", "valueChanged",
                     "(Ljavax/swing/event/ListSelectionEvent;)V", ev);
}

/* ------------------------------------------------------------ borders */
static void sw_border_insets(int64_t b, int32_t *top, int32_t *left,
                             int32_t *bottom, int32_t *right) {
  *top = *left = *bottom = *right = 0;
  if (!b) return;
  if (sw_class_is(b, "javax/swing/border/EmptyBorder") ||
      sw_class_is(b, "javax/swing/border/MatteBorder")) {
    sw_border_obj *o = sw_border_of(b);
    *top = o->i0; *left = o->i1; *bottom = o->i2; *right = o->i3;
  } else if (sw_class_is(b, "javax/swing/border/LineBorder")) {
    int32_t t = sw_border_of(b)->i0; if (t < 1) t = 1;
    *top = *left = *bottom = *right = t;
  } else if (sw_class_is(b, "javax/swing/border/BevelBorder") ||
             sw_class_is(b, "javax/swing/border/EtchedBorder")) {
    *top = *left = *bottom = *right = 2;
  } else if (sw_class_is(b, "javax/swing/border/CompoundBorder")) {
    sw_border_obj *o = sw_border_of(b);
    int32_t t1,l1,b1,r1,t2,l2,b2,r2;
    sw_border_insets(o->x0, &t1, &l1, &b1, &r1);
    sw_border_insets(o->x1, &t2, &l2, &b2, &r2);
    *top = t1+t2; *left = l1+l2; *bottom = b1+b2; *right = r1+r2;
  } else if (sw_class_is(b, "javax/swing/border/TitledBorder")) {
    sw_border_obj *o = sw_border_of(b);
    int32_t t=0,l=0,bo=0,r=0;
    sw_border_insets(o->x0, &t, &l, &bo, &r);
    int32_t th = o->x3 ? font_size_of(o->x3) + 6 : 18;
    *top = t + (o->i1 == 4 || o->i1 == 6 ? 0 : th);
    *left = l; *bottom = bo + (o->i1 == 6 ? th : 0); *right = r;
  } else if (!sw_class_is(b, "javax/swing/border/Border") &&
             !sw_class_is(b, "javax/swing/border/AbstractBorder")) {
    int64_t av[1] = {0};
    int64_t r = call_cb(b, "javax/swing/border/Border", "getBorderInsets",
                        "(Ljava/awt/Component;)Ljava/awt/Insets;", av, 1, NULL);
    if (r) {
      *top = (int32_t)*(int64_t *)((char *)(intptr_t)r + 8);
      *left = (int32_t)*(int64_t *)((char *)(intptr_t)r + 16);
      *bottom = (int32_t)*(int64_t *)((char *)(intptr_t)r + 24);
      *right = (int32_t)*(int64_t *)((char *)(intptr_t)r + 32);
    }
  }
}

static void sw_paint_border_obj(int64_t b, int64_t comp, int64_t g,
                                int32_t x, int32_t y, int32_t w, int32_t h) {
  if (!b || w <= 0 || h <= 0) return;
  awt_graphics *gg = gfx_of(g);
  if (sw_class_is(b, "javax/swing/border/EmptyBorder")) return;
  if (sw_class_is(b, "javax/swing/border/LineBorder")) {
    sw_border_obj *o = sw_border_of(b);
    int32_t t = o->i0 < 1 ? 1 : o->i0;
    int32_t col = o->x0 ? color_argb(o->x0) : 0xff000000;
    sw_fill(gg, x, y, w, t, col);
    sw_fill(gg, x, y + h - t, w, t, col);
    sw_fill(gg, x, y, t, h, col);
    sw_fill(gg, x + w - t, y, t, h, col);
    return;
  }
  if (sw_class_is(b, "javax/swing/border/BevelBorder")) {
    sw_border_obj *o = sw_border_of(b);
    int32_t raised = o->i0 == 0;
    int32_t hi = o->x0 ? color_argb(o->x0) : (raised ? 0xffffffff : 0xff808080);
    int32_t lo = o->x2 ? color_argb(o->x2) : (raised ? 0xff404040 : 0xffffffff);
    sw_fill(gg, x, y, w, 1, hi); sw_fill(gg, x, y, 1, h, hi);
    sw_fill(gg, x, y + h - 1, w, 1, lo); sw_fill(gg, x + w - 1, y, 1, h, lo);
    if (w > 2 && h > 2) {
      sw_fill(gg, x+1, y+1, w-2, 1, hi); sw_fill(gg, x+1, y+1, 1, h-2, hi);
      sw_fill(gg, x+1, y+h-2, w-2, 1, lo); sw_fill(gg, x+w-2, y+1, 1, h-2, lo);
    }
    return;
  }
  if (sw_class_is(b, "javax/swing/border/EtchedBorder")) {
    int32_t hi = 0xfff0f0f0, lo = 0xff808080;
    sw_fill(gg, x, y, w, 1, hi); sw_fill(gg, x, y, 1, h, hi);
    sw_fill(gg, x, y+h-1, w, 1, lo); sw_fill(gg, x+w-1, y, 1, h, lo);
    if (w > 2 && h > 2) {
      sw_fill(gg, x+1, y+1, w-2, 1, lo); sw_fill(gg, x+1, y+1, 1, h-2, lo);
      sw_fill(gg, x+1, y+h-2, w-2, 1, hi); sw_fill(gg, x+w-2, y+1, 1, h-2, hi);
    }
    return;
  }
  if (sw_class_is(b, "javax/swing/border/MatteBorder")) {
    sw_border_obj *o = sw_border_of(b);
    int32_t col = o->x0 ? color_argb(o->x0) : 0xff000000;
    if (o->i0 > 0) sw_fill(gg, x, y, w, o->i0, col);
    if (o->i1 > 0) sw_fill(gg, x, y, o->i1, h, col);
    if (o->i2 > 0) sw_fill(gg, x, y+h-o->i2, w, o->i2, col);
    if (o->i3 > 0) sw_fill(gg, x+w-o->i3, y, o->i3, h, col);
    return;
  }
  if (sw_class_is(b, "javax/swing/border/CompoundBorder")) {
    sw_border_obj *o = sw_border_of(b);
    sw_paint_border_obj(o->x0, comp, g, x, y, w, h);
    int32_t t,l,bo,r;
    sw_border_insets(o->x0, &t, &l, &bo, &r);
    sw_paint_border_obj(o->x1, comp, g, x+l, y+t, w-l-r, h-t-bo);
    return;
  }
  if (sw_class_is(b, "javax/swing/border/TitledBorder")) {
    sw_border_obj *o = sw_border_of(b);
    sw_paint_border_obj(o->x0, comp, g, x, y, w, h);
    int32_t t,l,bo,r;
    sw_border_insets(o->x0, &t, &l, &bo, &r);
    if (o->x1) {
      int64_t f = o->x3 ? o->x3 : default_font();
      int32_t col = o->x2 ? color_argb(o->x2) : 0xff000000;
      int32_t tw = sw_text_w(f, o->x1);
      int32_t tx = x + l + 2;
      if (o->i0 == 2) tx = x + (w - tw) / 2;
      else if (o->i0 == 3) tx = x + w - r - tw - 2;
      int32_t ty = y + font_size_of(f) + 1;
      sw_text(gg, o->x1, tx, ty, col, f);
    }
    return;
  }
  if (!sw_class_is(b, "javax/swing/border/Border") &&
      !sw_class_is(b, "javax/swing/border/AbstractBorder")) {
    int64_t av[5] = {comp, g, x, y, w};
    av[0] = comp; av[1] = g; av[2] = x; av[3] = y; av[4] = 0;
    int64_t av2[5] = {comp, g, x, y, w};
    (void)av; (void)av2;
    call_cb(b, "javax/swing/border/Border", "paintBorder",
            "(Ljava/awt/Component;Ljava/awt/Graphics;IIII)V",
            (int64_t[]){comp, g, x, y, w, h}, 6, NULL);
  }
}

static void sw_border_rect(int64_t o, int64_t g, int32_t x, int32_t y, int32_t w, int32_t h) {
  swing_extra *s = sw_of(o);
  if (!s->border) return;
  sw_paint_border_obj(s->border, o, g, x, y, w, h);
}

/* ---------------------------------------------------------- paint state */
static int64_t sw_sub_graphics(int64_t g, int32_t x, int32_t y, int32_t w, int32_t h) {
  const char *cn = g ? jc_class_of(g)->name : "";
  int64_t ng = new_obj(cn && strstr(cn, "2D") ? cn : "java/awt/Graphics");
  if (!ng || !g) return ng;
  awt_graphics *src = gfx_of(g), *dst = gfx_of(ng);
  *dst = *src;
  j2d_xf_init(src);
  memcpy(dst->xf, src->xf, sizeof(dst->xf));
  j2d_xf_concat(dst, 1, 0, 0, 1, (double)x, (double)y);
  double sx0 = (double)x, sy0 = (double)y, sx1 = (double)x + (double)w, sy1 = (double)y + (double)h;
  double x0,y0,x1,y1,tx,ty;
  j2d_xf_apply(src->xf, sx0, sy0, &x0, &y0);
  j2d_xf_apply(src->xf, sx1, sy1, &x1, &y1);
  if (x1 < x0) { tx = x0; x0 = x1; x1 = tx; }
  if (y1 < y0) { ty = y0; y0 = y1; y1 = ty; }
  int32_t cx0 = (int32_t)floor(x0), cy0 = (int32_t)floor(y0);
  int32_t cx1 = (int32_t)ceil(x1), cy1 = (int32_t)ceil(y1);
  if (src->hasClip) {
    if (cx0 < src->clipX) cx0 = src->clipX;
    if (cy0 < src->clipY) cy0 = src->clipY;
    if (cx1 > src->clipX + src->clipW) cx1 = src->clipX + src->clipW;
    if (cy1 > src->clipY + src->clipH) cy1 = src->clipY + src->clipH;
  }
  dst->clipX = cx0; dst->clipY = cy0;
  dst->clipW = cx1 > cx0 ? cx1 - cx0 : 0;
  dst->clipH = cy1 > cy0 ? cy1 - cy0 : 0;
  dst->hasClip = 1;
  return ng;
}

/* ------------------------------------------------------- preferred size */
static int32_t sw_kind(int64_t o) {
  if (!o) return 0;
  if (sw_class_is(o, "javax/swing/JButton")) return 1;
  if (sw_class_is(o, "javax/swing/JCheckBox")) return 3;
  if (sw_class_is(o, "javax/swing/JRadioButton")) return 4;
  if (sw_class_is(o, "javax/swing/JToggleButton")) return 2;
  if (sw_class_is(o, "javax/swing/JCheckBoxMenuItem")) return 6;
  if (sw_class_is(o, "javax/swing/JRadioButtonMenuItem")) return 7;
  if (sw_class_is(o, "javax/swing/JMenu")) return 8;
  if (sw_class_is(o, "javax/swing/JMenuItem")) return 5;
  if (sw_class_is(o, "javax/swing/JLabel")) return 9;
  if (sw_class_is(o, "javax/swing/JPasswordField")) return 10;
  if (sw_class_is(o, "javax/swing/JTextField")) return 11;
  if (sw_class_is(o, "javax/swing/JTextArea")) return 12;
  if (sw_class_is(o, "javax/swing/JComboBox")) return 13;
  if (sw_class_is(o, "javax/swing/JList")) return 14;
  if (sw_class_is(o, "javax/swing/JScrollPane")) return 15;
  if (sw_class_is(o, "javax/swing/JViewport")) return 16;
  if (sw_class_is(o, "javax/swing/JScrollBar")) return 17;
  if (sw_class_is(o, "javax/swing/JSlider")) return 18;
  if (sw_class_is(o, "javax/swing/JProgressBar")) return 19;
  if (sw_class_is(o, "javax/swing/JTable")) return 20;
  if (sw_class_is(o, "javax/swing/JTabbedPane")) return 21;
  if (sw_class_is(o, "javax/swing/JSplitPane")) return 22;
  if (sw_class_is(o, "javax/swing/JMenuBar")) return 23;
  if (sw_class_is(o, "javax/swing/JPopupMenu")) return 24;
  if (sw_class_is(o, "javax/swing/JToolBar")) return 25;
  if (sw_class_is(o, "javax/swing/JFrame")) return 26;
  if (sw_class_is(o, "javax/swing/JDialog")) return 27;
  if (sw_class_is(o, "javax/swing/JWindow")) return 28;
  if (sw_class_is(o, "javax/swing/Box$Filler")) return 29;
  if (sw_class_is(o, "javax/swing/JPanel")) return 30;
  return 31;
}

static int64_t sw_model_size(int64_t model) {
  if (!model) return 0;
  if (sw_class_is(model, "javax/swing/DefaultListModel") ||
      sw_class_is(model, "javax/swing/DefaultComboBoxModel")) {
    return jc_list_size(sw_list_ensure(model));
  }
  return call_cb(model, "javax/swing/ListModel", "getSize", "()I", NULL, 0, NULL);
}
static int64_t sw_model_get(int64_t model, int32_t i) {
  if (!model) return 0;
  if (sw_class_is(model, "javax/swing/DefaultListModel") ||
      sw_class_is(model, "javax/swing/DefaultComboBoxModel")) {
    int64_t l = sw_list_ensure(model);
    if (i < 0 || i >= jc_list_size(l)) return 0;
    return jc_list_get(l, i);
  }
  int64_t av[1] = {i};
  return call_cb(model, "javax/swing/ListModel", "getElementAt",
                 "(I)Ljava/lang/Object;", av, 1, NULL);
}
static int64_t sw_list_items_for(int64_t o) {
  swing_extra *s = sw_of(o);
  awt_comp *c = comp_of(o);
  if (s->listModel) return sw_list_ensure(s->listModel);
  if (!c->items) c->items = new_list();
  return c->items;
}
static int32_t sw_list_count(int64_t o) {
  swing_extra *s = sw_of(o);
  awt_comp *c = comp_of(o);
  if (s->listModel) return (int32_t)sw_model_size(s->listModel);
  return c->items ? jc_list_size(c->items) : 0;
}
static int64_t sw_list_at(int64_t o, int32_t i) {
  swing_extra *s = sw_of(o);
  awt_comp *c = comp_of(o);
  if (s->listModel) return sw_model_get(s->listModel, i);
  if (!c->items || i < 0 || i >= jc_list_size(c->items)) return 0;
  return jc_list_get(c->items, i);
}
static int sw_list_is_selected(int64_t o, int32_t idx) {
  swing_extra *s = sw_of(o);
  if (s->selectedIndices) {
    int64_t l = s->selectedIndices;
    for (int32_t i = 0; i < jc_list_size(l); i++)
      if ((int32_t)*(int64_t *)((char *)(intptr_t)jc_list_get(l, i) + 8) == idx) return 1;
    return 0;
  }
  return comp_of(o)->selectedIndex == idx;
}
static void sw_list_clear_selection(int64_t o) {
  swing_extra *s = sw_of(o);
  comp_of(o)->selectedIndex = -1;
  comp_of(o)->selected = 0;
  if (s->selectedIndices) jc_list_clear(s->selectedIndices);
}

static int32_t sw_pref_w_impl(int64_t o) {
  awt_comp *c = comp_of(o);
  swing_extra *s = sw_of(o);
  int64_t font = c->font ? c->font : default_font();
  int32_t fh = font_size_of(font) + 5;
  int k = sw_kind(o);
  switch (k) {
    case 1: case 2: case 3: case 4: {
      int32_t tw = sw_text_w(font, c->text);
      int32_t iconw = 0;
      if (s->icon) {
        if (sw_class_is(s->icon, "javax/swing/ImageIcon")) iconw = sw_icon_of(s->icon)->image ? image_of(sw_icon_of(s->icon)->image)->w + 4 : 0;
        else iconw = call_cb(s->icon, "javax/swing/Icon", "getIconWidth", "()I", NULL, 0, NULL) + 4;
      }
      int32_t w = tw + iconw + 22;
      if (k == 3 || k == 4) w += 18;
      return w < 40 ? 40 : w;
    }
    case 5: case 6: case 7: case 8:
      return sw_text_w(font, c->text) + 28;
    case 9: {
      int32_t tw = sw_text_w(font, c->text);
      int32_t iw = 0;
      if (s->icon) iw = sw_class_is(s->icon, "javax/swing/ImageIcon") ? (sw_icon_of(s->icon)->image ? image_of(sw_icon_of(s->icon)->image)->w : 0) : call_cb(s->icon, "javax/swing/Icon", "getIconWidth", "()I", NULL, 0, NULL);
      return tw + iw + (tw && iw ? 4 : 0) + 4;
    }
    case 10: case 11: {
      if (c->columns > 0) return c->columns * font_char_width(font, 'm') + 10;
      int32_t tw = sw_text_w(font, c->text);
      return (tw > 0 ? tw : 80) + 12;
    }
    case 12: {
      int32_t w = 0;
      int64_t txt = c->text ? c->text : S("");
      jc_string *st = (jc_string *)(intptr_t)txt;
      int32_t cur = 0;
      for (int32_t i = 0; i < st->length; i++) {
        if (st->chars[i] == '\n') { if (cur > w) w = cur; cur = 0; }
        else cur += font_char_width(font, st->chars[i]);
      }
      if (cur > w) w = cur;
      if (c->columns > 0) { int32_t cw = c->columns * font_char_width(font, 'm'); if (cw > w) w = cw; }
      return (w > 0 ? w : 100) + 12;
    }
    case 13: {
      int32_t w = 0;
      int32_t n = sw_list_count(o);
      for (int32_t i = 0; i < n; i++) {
        int32_t tw = sw_text_w(font, sw_obj_str(sw_list_at(o, i)));
        if (tw > w) w = tw;
      }
      return (w > 0 ? w : 80) + 32;
    }
    case 14: {
      awt_comp *c2 = comp_of(o);
      int32_t w = 0, n = sw_list_count(o);
      for (int32_t i = 0; i < n; i++) {
        int32_t tw = sw_text_w(font, sw_obj_str(sw_list_at(o, i)));
        if (tw > w) w = tw;
      }
      int32_t rows = s->visibleRows > 0 ? s->visibleRows : 8;
      (void)rows;
      if (c2->prefSet) return c2->prefW;
      return (w > 0 ? w : 80) + 20;
    }
    case 15: {
      int64_t view = s->viewport ? sw_of(s->viewport)->view : s->view;
      if (view) return sw_pref_w_impl(view) + 20;
      return 200;
    }
    case 16: {
      if (s->view) return sw_pref_w_impl(s->view);
      return 100;
    }
    case 17: return c->orientation == 0 ? 100 : 16;
    case 18: return c->orientation == 0 ? 200 : 24;
    case 19: return c->orientation == 0 ? 120 : 20;
    case 20: {
      int64_t m = s->tableModel;
      int32_t cols = m ? (int32_t)call_cb(m, "javax/swing/table/TableModel", "getColumnCount", "()I", NULL, 0, NULL) : 0;
      if (m && sw_class_is(m, "javax/swing/table/DefaultTableModel")) cols = jc_list_size(sw_table_model_of(m)->cols);
      return cols > 0 ? cols * 80 : 160;
    }
    case 21: {
      int32_t maxw = 80;
      if (s->tabs) {
        for (int32_t i = 0; i < jc_list_size(s->tabs); i++) {
          int64_t ch = jc_list_get(s->tabs, i);
          int32_t cw = sw_pref_w_impl(ch); if (cw > maxw) maxw = cw;
        }
      }
      return maxw + 12;
    }
    case 22: {
      int32_t lw = s->left ? sw_pref_w_impl(s->left) : 80;
      int32_t rw = s->right ? sw_pref_w_impl(s->right) : 80;
      return s->splitOrientation == 1 ? lw + rw + s->dividerSize : (lw > rw ? lw : rw);
    }
    case 23: {
      int32_t w = 0;
      if (c->components) for (int32_t i = 0; i < jc_list_size(c->components); i++) {
        int64_t ch = jc_list_get(c->components, i);
        w += sw_pref_w_impl(ch) + 8;
      }
      return w > 0 ? w + 8 : 100;
    }
    case 24: {
      int32_t w = 80;
      if (c->components) for (int32_t i = 0; i < jc_list_size(c->components); i++) {
        int32_t cw = sw_pref_w_impl(jc_list_get(c->components, i));
        if (cw > w) w = cw;
      }
      return w;
    }
    case 25: {
      int32_t w = 0;
      if (c->components && c->orientation == 0) for (int32_t i = 0; i < jc_list_size(c->components); i++) w += sw_pref_w_impl(jc_list_get(c->components, i));
      else if (c->components) for (int32_t i = 0; i < jc_list_size(c->components); i++) { int32_t cw = sw_pref_w_impl(jc_list_get(c->components, i)); if (cw > w) w = cw; }
      return w > 0 ? w : 100;
    }
    case 26: case 27: case 28: {
      int32_t wp = 0;
      if (s->contentPane) wp = sw_pref_w_impl(s->contentPane);
      if (s->jmenuBar) { int32_t mw = sw_pref_w_impl(s->jmenuBar); if (mw > wp) wp = mw; }
      return wp > 0 ? wp + 8 : 200;
    }
    case 29: return c->prefSet ? c->prefW : (c->w > 0 ? c->w : 0);
    case 30: {
      if (c->layout) {
        int64_t d = layout_preferred(c->layout, o, 0);
        return dim_w(d);
      }
      int32_t w = 0;
      if (c->components) for (int32_t i = 0; i < jc_list_size(c->components); i++) {
        int32_t cw = sw_pref_w_impl(jc_list_get(c->components, i));
        if (cw > w) w = cw;
      }
      return w > 0 ? w : 100;
    }
    default: return 80;
  }
}

static int32_t sw_pref_h_impl(int64_t o) {
  awt_comp *c = comp_of(o);
  swing_extra *s = sw_of(o);
  int64_t font = c->font ? c->font : default_font();
  int32_t fh = font_size_of(font) + 5;
  int k = sw_kind(o);
  switch (k) {
    case 1: case 2: case 3: case 4: return fh + 8 < 24 ? 24 : fh + 8;
    case 5: case 6: case 7: case 8: return fh + 4 < 18 ? 18 : fh + 4;
    case 9: return fh + 2;
    case 10: case 11: return fh + 8 < 24 ? 24 : fh + 8;
    case 12: {
      int32_t lines = 1;
      int64_t txt = c->text ? c->text : S("");
      jc_string *st = (jc_string *)(intptr_t)txt;
      for (int32_t i = 0; i < st->length; i++) if (st->chars[i] == '\n') lines++;
      if (c->rows > lines) lines = c->rows;
      return lines * fh + 8;
    }
    case 13: return fh + 8 < 24 ? 24 : fh + 8;
    case 14: {
      int32_t rows = s->visibleRows > 0 ? s->visibleRows : 8;
      int32_t rh = s->fixedCellHeight > 0 ? s->fixedCellHeight : fh;
      return rows * rh + 4;
    }
    case 15: {
      int64_t view = s->viewport ? sw_of(s->viewport)->view : s->view;
      if (view) return sw_pref_h_impl(view) + 20;
      return 100;
    }
    case 16: {
      if (s->view) return sw_pref_h_impl(s->view);
      return 100;
    }
    case 17: return c->orientation == 0 ? 16 : 100;
    case 18: return c->orientation == 0 ? 24 : 200;
    case 19: return c->orientation == 0 ? 20 : 120;
    case 20: {
      int32_t rows = 0;
      if (s->tableModel) {
        if (sw_class_is(s->tableModel, "javax/swing/table/DefaultTableModel"))
          rows = jc_list_size(sw_table_model_of(s->tableModel)->rows);
        else rows = (int32_t)call_cb(s->tableModel, "javax/swing/table/TableModel", "getRowCount", "()I", NULL, 0, NULL);
      }
      int32_t rh = s->rowHeight > 0 ? s->rowHeight : 16;
      return rows * rh + 24;
    }
    case 21: {
      int32_t maxh = 80;
      if (s->tabs) for (int32_t i = 0; i < jc_list_size(s->tabs); i++) {
        int32_t ch = sw_pref_h_impl(jc_list_get(s->tabs, i));
        if (ch > maxh) maxh = ch;
      }
      return maxh + 28;
    }
    case 22: {
      int32_t lh = s->left ? sw_pref_h_impl(s->left) : 80;
      int32_t rh = s->right ? sw_pref_h_impl(s->right) : 80;
      return s->splitOrientation == 0 ? lh + rh + s->dividerSize : (lh > rh ? lh : rh);
    }
    case 23: return 20;
    case 24: {
      int32_t n = c->components ? jc_list_size(c->components) : 0;
      return n * 20 + 4;
    }
    case 25: {
      int32_t h = 0;
      if (c->components && c->orientation == 1) for (int32_t i = 0; i < jc_list_size(c->components); i++) h += sw_pref_h_impl(jc_list_get(c->components, i));
      else if (c->components) for (int32_t i = 0; i < jc_list_size(c->components); i++) { int32_t ch = sw_pref_h_impl(jc_list_get(c->components, i)); if (ch > h) h = ch; }
      return h > 0 ? h : 30;
    }
    case 26: case 27: case 28: {
      int32_t hp = 0;
      if (s->contentPane) hp = sw_pref_h_impl(s->contentPane);
      if (s->jmenuBar) hp += 20;
      return hp > 0 ? hp + 8 : 120;
    }
    case 29: return c->prefSet ? c->prefH : (c->h > 0 ? c->h : 0);
    case 30: {
      if (c->layout) {
        int64_t d = layout_preferred(c->layout, o, 0);
        return dim_h(d);
      }
      int32_t h = 0;
      if (c->components) for (int32_t i = 0; i < jc_list_size(c->components); i++) {
        int32_t ch = sw_pref_h_impl(jc_list_get(c->components, i));
        if (ch > h) h = ch;
      }
      return h > 0 ? h : 40;
    }
    default: return 24;
  }
}

static int64_t swing_comp_pref(int64_t o, int is_h, int *handled) {
  *handled = 0;
  if (!o || !sw_is_swing(o)) return 0;
  awt_comp *c = comp_of(o);
  if (c->prefSet) { *handled = 1; return is_h ? c->prefH : c->prefW; }
  *handled = 1;
  return is_h ? sw_pref_h_impl(o) : sw_pref_w_impl(o);
}

/* ------------------------------------------------------------ table data */
static int32_t sw_table_rows(int64_t model) {
  if (!model) return 0;
  if (sw_class_is(model, "javax/swing/table/DefaultTableModel"))
    return jc_list_size(sw_table_model_of(model)->rows);
  return (int32_t)call_cb(model, "javax/swing/table/TableModel", "getRowCount", "()I", NULL, 0, NULL);
}
static int32_t sw_table_cols(int64_t model) {
  if (!model) return 0;
  if (sw_class_is(model, "javax/swing/table/DefaultTableModel"))
    return jc_list_size(sw_table_model_of(model)->cols);
  return (int32_t)call_cb(model, "javax/swing/table/TableModel", "getColumnCount", "()I", NULL, 0, NULL);
}
static int64_t sw_table_colname(int64_t model, int32_t col) {
  if (!model) return S("");
  if (sw_class_is(model, "javax/swing/table/DefaultTableModel")) {
    int64_t l = sw_table_model_of(model)->cols;
    if (col < 0 || col >= jc_list_size(l)) return S("");
    int64_t v = jc_list_get(l, col);
    return v ? sw_obj_str(v) : S("");
  }
  int64_t av[1] = {col};
  return call_cb(model, "javax/swing/table/TableModel", "getColumnName", "(I)Ljava/lang/String;", av, 1, NULL);
}
static int64_t sw_table_value(int64_t model, int32_t row, int32_t col) {
  if (!model) return 0;
  if (sw_class_is(model, "javax/swing/table/DefaultTableModel")) {
    sw_table_model *tm = sw_table_model_of(model);
    if (row < 0 || row >= jc_list_size(tm->rows)) return 0;
    int64_t r = jc_list_get(tm->rows, row);
    if (!r || col < 0 || col >= jc_list_size(r)) return 0;
    return jc_list_get(r, col);
  }
  int64_t av[2] = {row, col};
  return call_cb(model, "javax/swing/table/TableModel", "getValueAt", "(II)Ljava/lang/Object;", av, 2, NULL);
}
static void sw_table_set(int64_t model, int32_t row, int32_t col, int64_t val) {
  if (!model) return;
  if (sw_class_is(model, "javax/swing/table/DefaultTableModel")) {
    sw_table_model *tm = sw_table_model_of(model);
    if (row < 0 || row >= jc_list_size(tm->rows)) return;
    int64_t r = jc_list_get(tm->rows, row);
    while (jc_list_size(r) <= col) jc_list_add(r, 0);
    jc_list_set(r, col, val);
    return;
  }
  int64_t av[3] = {val, row, col};
  call_cb(model, "javax/swing/table/TableModel", "setValueAt", "(Ljava/lang/Object;II)V", av, 3, NULL);
}

/* ----------------------------------------------------------- view layout */
static void sw_layout(int64_t o);

static void sw_layout_viewport(int64_t o) {
  awt_comp *c = comp_of(o);
  swing_extra *s = sw_of(o);
  int64_t view = s->view;
  int32_t vw = 0, vh = 0;
  if (view) {
    vw = sw_pref_w_impl(view);
    vh = sw_pref_h_impl(view);
  }
  if (vw < c->w) vw = c->w;
  if (vh < c->h) vh = c->h;
  s->viewW = vw; s->viewH = vh;
  int32_t maxx = vw > c->w ? vw - c->w : 0;
  int32_t maxy = vh > c->h ? vh - c->h : 0;
  if (s->posX < 0) s->posX = 0;
  if (s->posY < 0) s->posY = 0;
  if (s->posX > maxx) s->posX = maxx;
  if (s->posY > maxy) s->posY = maxy;
  if (view) {
    awt_comp *vc = comp_of(view);
    vc->x = -s->posX; vc->y = -s->posY; vc->w = vw; vc->h = vh; vc->valid = 0;
    if (sw_is_swing(view)) sw_layout(view);
  }
}

static void sw_scrollpanes_layout(int64_t o) {
  awt_comp *c = comp_of(o);
  swing_extra *s = sw_of(o);
  int64_t vp = s->viewport;
  if (!vp) return;
  int64_t view = sw_of(vp)->view;
  int32_t vpw = c->w, vph = c->h;
  int32_t vprefW = view ? sw_pref_w_impl(view) : 0;
  int32_t vprefH = view ? sw_pref_h_impl(view) : 0;
  int32_t sb = 16;
  int needV = s->vPolicy == 22 || (s->vPolicy == 20 && vprefH > c->h);
  int needH = s->hPolicy == 22 || (s->hPolicy == 20 && vprefW > c->w);
  if (needV) vpw -= sb;
  if (needH) vph -= sb;
  if (vpw < 0) vpw = 0;
  if (vph < 0) vph = 0;
  awt_comp *vpc = comp_of(vp);
  vpc->x = 0; vpc->y = 0; vpc->w = vpw; vpc->h = vph;
  sw_layout_viewport(vp);
  swing_extra *vps = sw_of(vp);
  if (needV) {
    if (!s->left) {
      s->left = new_obj("javax/swing/JScrollBar");
      comp_init(s->left, 0, 1);
      comp_of(s->left)->orientation = 1;
    }
    awt_comp *vb = comp_of(s->left);
    vb->orientation = 1;
    vb->x = c->w - sb; vb->y = 0; vb->w = sb; vb->h = vph;
    vb->scrollMin = 0; vb->scrollMax = vps->viewH;
    vb->scrollVisible = vph; vb->scrollValue = vps->posY;
    vb->unitInc = 10; vb->blockInc = vph > 10 ? vph - 10 : 10;
  }
  if (needH) {
    if (!s->right) {
      s->right = new_obj("javax/swing/JScrollBar");
      comp_init(s->right, 0, 1);
      comp_of(s->right)->orientation = 0;
    }
    awt_comp *hb = comp_of(s->right);
    hb->orientation = 0;
    hb->x = 0; hb->y = c->h - sb; hb->w = vpw; hb->h = sb;
    hb->scrollMin = 0; hb->scrollMax = vps->viewW;
    hb->scrollVisible = vpw; hb->scrollValue = vps->posX;
    hb->unitInc = 10; hb->blockInc = vpw > 10 ? vpw - 10 : 10;
  }
}

static void sw_layout(int64_t o) {
  awt_comp *c = comp_of(o);
  swing_extra *s = sw_of(o);
  int k = sw_kind(o);
  if (k == 26 || k == 27 || k == 28) {
    int32_t menuH = 0;
    if (s->jmenuBar && comp_of(s->jmenuBar)->visible) {
      menuH = 20;
      awt_comp *mc = comp_of(s->jmenuBar);
      mc->x = 0; mc->y = 0; mc->w = c->w; mc->h = menuH;
      sw_layout(s->jmenuBar);
    }
    if (s->contentPane) {
      awt_comp *cc = comp_of(s->contentPane);
      cc->x = 0; cc->y = menuH; cc->w = c->w; cc->h = c->h - menuH;
      if (sw_is_swing(s->contentPane)) sw_layout(s->contentPane);
    }
    if (c->layout && c->components) layout_apply(c->layout, o);
  } else if (k == 15) {
    sw_scrollpanes_layout(o);
  } else if (k == 16) {
    sw_layout_viewport(o);
  } else if (k == 21) {
    int32_t tabH = 28;
    int32_t n = s->tabs ? jc_list_size(s->tabs) : 0;
    for (int32_t i = 0; i < n; i++) {
      int64_t ch = jc_list_get(s->tabs, i);
      awt_comp *cc = comp_of(ch);
      if (i == s->selectedTab) {
        cc->x = 0; cc->y = tabH; cc->w = c->w; cc->h = c->h - tabH;
        if (sw_is_swing(ch)) sw_layout(ch);
      } else {
        cc->x = 0; cc->y = tabH; cc->w = c->w; cc->h = c->h - tabH;
      }
    }
  } else if (k == 22) {
    int32_t div = s->dividerLocation;
    int32_t ds = s->dividerSize > 0 ? s->dividerSize : 10;
    if (s->splitOrientation == 1) {
      if (div < 0) div = (c->w - ds) / 2;
      if (div > c->w - ds) div = c->w - ds;
      if (div < 0) div = 0;
      if (s->left) { awt_comp *lc = comp_of(s->left); lc->x=0; lc->y=0; lc->w=div; lc->h=c->h; if(sw_is_swing(s->left)) sw_layout(s->left); }
      if (s->right) { awt_comp *rc = comp_of(s->right); rc->x=div+ds; rc->y=0; rc->w=c->w-div-ds; rc->h=c->h; if(sw_is_swing(s->right)) sw_layout(s->right); }
    } else {
      if (div < 0) div = (c->h - ds) / 2;
      if (div > c->h - ds) div = c->h - ds;
      if (div < 0) div = 0;
      if (s->left) { awt_comp *lc = comp_of(s->left); lc->x=0; lc->y=0; lc->w=c->w; lc->h=div; if(sw_is_swing(s->left)) sw_layout(s->left); }
      if (s->right) { awt_comp *rc = comp_of(s->right); rc->x=0; rc->y=div+ds; rc->w=c->w; rc->h=c->h-div-ds; if(sw_is_swing(s->right)) sw_layout(s->right); }
    }
    s->dividerLocation = div;
  } else if (k == 23) {
    if (c->components) {
      int32_t x = 4;
      for (int32_t i = 0; i < jc_list_size(c->components); i++) {
        int64_t ch = jc_list_get(c->components, i);
        int32_t w = sw_pref_w_impl(ch);
        awt_comp *cc = comp_of(ch);
        cc->x = x; cc->y = 0; cc->w = w; cc->h = c->h;
        x += w + 4;
      }
    }
  } else if (k == 25) {
    if (c->components) {
      int32_t pos = 4;
      for (int32_t i = 0; i < jc_list_size(c->components); i++) {
        int64_t ch = jc_list_get(c->components, i);
        awt_comp *cc = comp_of(ch);
        if (c->orientation == 1) {
          int32_t h = sw_pref_h_impl(ch);
          cc->x = 2; cc->y = pos; cc->w = c->w - 4; cc->h = h;
          pos += h;
        } else {
          int32_t w = sw_pref_w_impl(ch);
          cc->x = pos; cc->y = 2; cc->w = w; cc->h = c->h - 4;
          pos += w;
        }
      }
    }
  } else if (c->layout && c->is_container) {
    layout_apply(c->layout, o);
  }
}

/* ---------------------------------------------------------- painting UI */
static void sw_paint_default(int64_t o, int64_t g) {
  awt_comp *c = comp_of(o);
  swing_extra *s = sw_of(o);
  awt_graphics *gg = gfx_of(g);
  int k = sw_kind(o);
  int32_t w = c->w, h = c->h;
  if (w <= 0 || h <= 0) return;
  int32_t fg = c->fg ? color_argb(c->fg) : 0xff000000;
  if (!c->enabled) fg = 0xff808080;
  int32_t bg = c->bg ? color_argb(c->bg) : 0xffeeeeee;
  int64_t font = c->font ? c->font : default_font();
  int32_t fh = font_size_of(font) + 5;
  int32_t base = (h - fh) / 2 + font_size_of(font) - 1;
  if (base < 2) base = font_size_of(font) + 1;

  if (c->opaque && k != 3 && k != 4 && k != 5 && k != 6 && k != 7 && k != 8 && k != 23 && k != 24)
    sw_fill(gg, 0, 0, w, h, bg);
  else if (k == 5 || k == 6 || k == 7 || k == 8) {
    if (s->selected) sw_fill(gg, 0, 0, w, h, 0xff3399ff);
  }

  switch (k) {
    case 1: case 2: { /* JButton / JToggleButton */
      int32_t draw_bg = s->contentAreaFilled ? 1 : 0;
      if (s->pressed || s->selected) bg = 0xffb8b8b8;
      if (draw_bg) sw_fill(gg, 1, 1, w - 2, h - 2, bg);
      if (!s->border && s->borderPainted) {
        sw_frame(gg, 0, 0, w, h, 0xff7a7a7a);
        sw_fill(gg, 1, 1, w - 2, 1, 0xffffffff);
        sw_fill(gg, 1, 1, 1, h - 2, 0xffffffff);
      }
      if (s->icon) {
        if (sw_class_is(s->icon, "javax/swing/ImageIcon")) {
          sw_icon_obj *ic = sw_icon_of(s->icon);
          if (ic->image) {
            int32_t iw = image_of(ic->image)->w, ih = image_of(ic->image)->h;
            int32_t ix = (w - iw) / 2, iy = (h - ih) / 2;
            j2d_draw_image_impl(gg, ic->image, ix, iy, iw, ih, 0, 0);
          }
        }
      } else if (c->text) {
        int32_t tw = sw_text_w(font, c->text);
        int32_t tx = (w - tw) / 2;
        if (s->horizontalAlignment == 2) tx = 6;
        else if (s->horizontalAlignment == 4) tx = w - tw - 6;
        sw_text(gg, c->text, tx, base, fg, font);
      }
      break;
    }
    case 3: case 4: { /* checkbox / radio */
      int32_t bx = 4, by = (h - 14) / 2;
      if (by < 2) by = 2;
      if (k == 3) {
        sw_fill(gg, bx, by, 14, 14, 0xffffffff);
        sw_frame(gg, bx, by, 14, 14, 0xff404040);
        if (s->selected) {
          sw_fill(gg, bx + 3, by + 3, 8, 8, 0xff1e6fb8);
        }
      } else {
        sw_set_color(gg, 0xff404040);
        j2d_fill_ellipse_xy(gg, bx, by, 14, 14, 1);
        sw_set_color(gg, 0xffffffff);
        j2d_fill_ellipse_xy(gg, bx + 1, by + 1, 12, 12, 1);
        if (s->selected) {
          sw_set_color(gg, 0xff1e6fb8);
          j2d_fill_ellipse_xy(gg, bx + 4, by + 4, 6, 6, 1);
        }
      }
      if (c->text) sw_text(gg, c->text, bx + 20, base, fg, font);
      break;
    }
    case 5: case 6: case 7: case 8: { /* menu item / menu */
      if (k == 6) { /* checkbox menu item */
        int32_t by = (h - 12) / 2;
        sw_fill(gg, 5, by, 12, 12, 0xffffffff);
        sw_frame(gg, 5, by, 12, 12, 0xff404040);
        if (s->selected) sw_fill(gg, 8, by + 3, 6, 6, 0xff1e6fb8);
      } else if (k == 7) {
        int32_t by = (h - 12) / 2;
        sw_set_color(gg, 0xff404040);
        j2d_fill_ellipse_xy(gg, 5, by, 12, 12, 1);
        if (s->selected) { sw_set_color(gg, 0xff1e6fb8); j2d_fill_ellipse_xy(gg, 8, by + 3, 6, 6, 1); }
      }
      if (c->text) {
        int32_t tx = (k == 6 || k == 7) ? 24 : 10;
        int32_t tc = s->selected ? 0xffffffff : fg;
        sw_text(gg, c->text, tx, base, tc, font);
      }
      break;
    }
    case 9: { /* JLabel */
      int32_t tw = sw_text_w(font, c->text);
      int32_t iw = 0, ih = 0;
      if (s->icon && sw_class_is(s->icon, "javax/swing/ImageIcon")) {
        sw_icon_obj *ic = sw_icon_of(s->icon);
        if (ic->image) { iw = image_of(ic->image)->w; ih = image_of(ic->image)->h; }
      }
      int32_t tx = 2;
      if (s->horizontalAlignment == 0) tx = (w - tw - iw) / 2;
      else if (s->horizontalAlignment == 4) tx = w - tw - iw - 2;
      if (s->icon && iw > 0) {
        sw_icon_obj *ic = sw_icon_of(s->icon);
        int32_t iy = (h - ih) / 2;
        j2d_draw_image_impl(gg, ic->image, tx, iy, iw, ih, 0, 0);
        tx += iw + 4;
      }
      if (c->text) {
        int32_t ty = base;
        if (s->verticalAlignment == 1) ty = font_size_of(font) + 1;
        else if (s->verticalAlignment == 3) ty = h - 2;
        sw_text(gg, c->text, tx, ty, fg, font);
      }
      break;
    }
    case 10: case 11: { /* text field / password */
      sw_fill(gg, 0, 0, w, h, c->enabled ? 0xffffffff : 0xfff0f0f0);
      sw_frame(gg, 0, 0, w, h, 0xff7a7a7a);
      sw_fill(gg, 1, 1, w - 2, 1, 0xff9a9a9a);
      int64_t txt = c->text ? c->text : S("");
      if (k == 10 && c->echoSet) {
        jc_string *st = (jc_string *)(intptr_t)txt;
        int64_t sb = jc_sb_new();
        for (int32_t i = 0; i < st->length; i++) jc_sb_append_char(sb, c->echoChar ? c->echoChar : '*');
        txt = jc_sb_to_string(sb);
      }
      sw_text(gg, txt, 5, base, fg, font);
      if (c->focusOwner) {
        int32_t cx = 5 + sw_text_w(font, txt);
        sw_fill(gg, cx, 3, 1, h - 6, fg);
      }
      break;
    }
    case 12: { /* text area */
      sw_fill(gg, 0, 0, w, h, c->enabled ? 0xffffffff : 0xfff0f0f0);
      sw_frame(gg, 0, 0, w, h, 0xff7a7a7a);
      int64_t txt = c->text ? c->text : S("");
      jc_string *st = (jc_string *)(intptr_t)txt;
      int32_t x0 = 5, y0 = font_size_of(font) + 3;
      int32_t start = 0;
      for (int32_t i = 0; i <= st->length; i++) {
        if (i == st->length || st->chars[i] == '\n') {
          int32_t n = i - start;
          if (n > 0) {
            int64_t sb = jc_sb_new();
            for (int32_t j = 0; j < n; j++) jc_sb_append_char(sb, st->chars[start + j]);
            sw_text(gg, jc_sb_to_string(sb), x0, y0, fg, font);
          }
          y0 += fh;
          start = i + 1;
          if (y0 > h) break;
        }
      }
      break;
    }
    case 13: { /* combo box */
      sw_fill(gg, 0, 0, w, h, 0xffffffff);
      sw_frame(gg, 0, 0, w, h, 0xff7a7a7a);
      int64_t sel = c->selected;
      if (!sel && c->selectedIndex >= 0) sel = sw_list_at(o, c->selectedIndex);
      if (sel) sw_text(gg, sw_obj_str(sel), 6, base, fg, font);
      int32_t ax = w - 16, ay = h / 2 - 2;
      sw_fill(gg, ax, ay, 8, 2, 0xff404040);
      sw_fill(gg, ax + 1, ay + 2, 6, 2, 0xff404040);
      sw_fill(gg, ax + 2, ay + 4, 4, 2, 0xff404040);
      sw_fill(gg, ax + 3, ay + 6, 2, 1, 0xff404040);
      break;
    }
    case 14: { /* list */
      sw_fill(gg, 0, 0, w, h, 0xffffffff);
      sw_frame(gg, 0, 0, w, h, 0xff7a7a7a);
      int32_t n = sw_list_count(o);
      int32_t rh = s->fixedCellHeight > 0 ? s->fixedCellHeight : fh;
      for (int32_t i = 0; i < n; i++) {
        int32_t y = 2 + i * rh;
        if (y >= h) break;
        int32_t sel = sw_list_is_selected(o, i);
        if (sel) sw_fill(gg, 2, y, w - 4, rh, 0xff3399ff);
        int64_t item = sw_list_at(o, i);
        sw_text(gg, sw_obj_str(item), 5, y + font_size_of(font) + 1,
                sel ? 0xffffffff : fg, font);
      }
      break;
    }
    case 15: { /* scroll pane */
      sw_fill(gg, 0, 0, w, h, bg);
      /* viewport and bars painted by children routine */
      break;
    }
    case 16: { /* viewport */
      sw_fill(gg, 0, 0, w, h, bg);
      break;
    }
    case 17: { /* scroll bar */
      sw_fill(gg, 0, 0, w, h, 0xffeeeeee);
      int32_t horiz = c->orientation == 0;
      int32_t min = c->scrollMin, max = c->scrollMax;
      int32_t vis = c->scrollVisible;
      int32_t span = max > min ? max - min : 1;
      if (vis < 1) vis = 1;
      if (vis > span) vis = span;
      int32_t trackLen = horiz ? w : h;
      int32_t thumbLen = (int32_t)((int64_t)trackLen * vis / span);
      if (thumbLen < 12) thumbLen = 12;
      if (thumbLen > trackLen) thumbLen = trackLen;
      int32_t range = trackLen - thumbLen;
      int32_t val = c->scrollValue - min;
      if (val < 0) val = 0;
      if (val > span - vis) val = span - vis;
      int32_t pos = (span > vis && range > 0) ? (int32_t)((int64_t)range * val / (span - vis)) : 0;
      if (horiz) sw_fill(gg, pos, 2, thumbLen, h - 4, 0xff9a9a9a);
      else sw_fill(gg, 2, pos, w - 4, thumbLen, 0xff9a9a9a);
      sw_frame(gg, 0, 0, w, h, 0xff7a7a7a);
      break;
    }
    case 18: { /* slider */
      sw_fill(gg, 0, 0, w, h, bg);
      int32_t horiz = c->orientation == 0;
      int32_t lo = s->min, hi = s->max;
      if (hi <= lo) hi = lo + 1;
      int32_t v = s->value; if (v < lo) v = lo; if (v > hi) v = hi;
      if (s->inverted) v = hi - (v - lo);
      if (horiz) {
        int32_t ty = h / 2 - 2;
        sw_fill(gg, 6, ty, w - 12, 4, 0xffb0b0b0);
        int32_t kx = 8 + (int32_t)((int64_t)(w - 16) * (v - lo) / (hi - lo));
        sw_fill(gg, kx - 5, h / 2 - 7, 10, 14, 0xff3399ff);
        sw_frame(gg, kx - 5, h / 2 - 7, 10, 14, 0xff1e6fb8);
      } else {
        int32_t tx = w / 2 - 2;
        sw_fill(gg, tx, 6, 4, h - 12, 0xffb0b0b0);
        int32_t ky = 8 + (int32_t)((int64_t)(h - 16) * (v - lo) / (hi - lo));
        sw_fill(gg, w / 2 - 7, ky - 5, 14, 10, 0xff3399ff);
        sw_frame(gg, w / 2 - 7, ky - 5, 14, 10, 0xff1e6fb8);
      }
      break;
    }
    case 19: { /* progress bar */
      sw_fill(gg, 0, 0, w, h, 0xffffffff);
      int32_t lo = s->min, hi = s->max;
      if (hi <= lo) hi = lo + 1;
      int32_t v = s->value; if (v < lo) v = lo; if (v > hi) v = hi;
      int32_t frac = (int32_t)((int64_t)(v - lo) * 100 / (hi - lo));
      if (c->orientation == 0) {
        int32_t fw = (w - 2) * frac / 100;
        sw_fill(gg, 1, 1, fw, h - 2, 0xff4a90e2);
      } else {
        int32_t fillh = (h - 2) * frac / 100;
        sw_fill(gg, 1, 1 + (h - 2 - fillh), w - 2, fillh, 0xff4a90e2);
      }
      sw_frame(gg, 0, 0, w, h, 0xff7a7a7a);
      if (s->stringPainted) {
        int64_t str = s->stringText ? s->stringText : 0;
        if (!str || !sw_class_is(str, "java/lang/String")) {
          char buf[32]; snprintf(buf, sizeof buf, "%d%%", frac);
          str = S(buf);
        }
        int32_t tw = sw_text_w(font, str);
        sw_text(gg, str, (w - tw) / 2, base, fg, font);
      }
      break;
    }
    case 20: { /* table */
      sw_fill(gg, 0, 0, w, h, 0xffffffff);
      sw_frame(gg, 0, 0, w, h, 0xff7a7a7a);
      int32_t cols = sw_table_cols(s->tableModel);
      int32_t rows = sw_table_rows(s->tableModel);
      int32_t rh = s->rowHeight > 0 ? s->rowHeight : 16;
      int32_t hh = c->enabled ? 20 : 20;
      int32_t colw = cols > 0 ? w / cols : w;
      sw_fill(gg, 1, 1, w - 2, hh - 1, 0xffe0e0e0);
      for (int32_t col = 0; col < cols; col++) {
        int32_t x = col * colw;
        if (col > 0) sw_fill(gg, x, 1, 1, h - 2, 0xffc0c0c0);
        int64_t name = sw_table_colname(s->tableModel, col);
        sw_text(gg, name ? name : S(""), x + 4, 15, fg, font);
      }
      sw_fill(gg, 1, hh, w - 2, 1, 0xff808080);
      for (int32_t row = 0; row < rows; row++) {
        int32_t y = hh + 1 + row * rh;
        if (y >= h) break;
        if (row == s->selectedRow) sw_fill(gg, 1, y, w - 2, rh, 0xff3399ff);
        for (int32_t col = 0; col < cols; col++) {
          int32_t x = col * colw;
          if (col > 0) sw_fill(gg, x, y, 1, rh, 0xffc0c0c0);
          int64_t v = sw_table_value(s->tableModel, row, col);
          int32_t tc = row == s->selectedRow ? 0xffffffff : fg;
          if (v) sw_text(gg, sw_obj_str(v), x + 4, y + font_size_of(font) + 1, tc, font);
        }
        sw_fill(gg, 1, y + rh - 1, w - 2, 1, 0xffd0d0d0);
      }
      break;
    }
    case 21: { /* tabbed pane */
      sw_fill(gg, 0, 0, w, h, bg);
      int32_t n = s->tabs ? jc_list_size(s->tabs) : 0;
      int32_t tabH = 28;
      int32_t x = 2;
      for (int32_t i = 0; i < n; i++) {
        int64_t title = s->tabTitles && i < jc_list_size(s->tabTitles) ? jc_list_get(s->tabTitles, i) : S("");
        int32_t tw = sw_text_w(font, title) + 16;
        int32_t selected = i == s->selectedTab;
        sw_fill(gg, x, 2, tw, tabH - 2, selected ? 0xffffffff : 0xffd6d6d6);
        sw_frame(gg, x, 2, tw, tabH - 2, 0xff7a7a7a);
        sw_text(gg, title, x + 8, 2 + (tabH - fh) / 2 + font_size_of(font) - 1, fg, font);
        x += tw;
      }
      sw_frame(gg, 1, tabH, w - 2, h - tabH - 1, 0xff7a7a7a);
      break;
    }
    case 22: { /* split pane */
      sw_fill(gg, 0, 0, w, h, bg);
      int32_t ds = s->dividerSize > 0 ? s->dividerSize : 10;
      int32_t div = s->dividerLocation;
      if (s->splitOrientation == 1) {
        if (div < 0) div = (w - ds) / 2;
        sw_fill(gg, div, 0, ds, h, 0xffc0c0c0);
        sw_fill(gg, div, 0, 1, h, 0xff7a7a7a);
        sw_fill(gg, div + ds - 1, 0, 1, h, 0xff7a7a7a);
      } else {
        if (div < 0) div = (h - ds) / 2;
        sw_fill(gg, 0, div, w, ds, 0xffc0c0c0);
        sw_fill(gg, 0, div, w, 1, 0xff7a7a7a);
        sw_fill(gg, 0, div + ds - 1, w, 1, 0xff7a7a7a);
      }
      break;
    }
    case 23: { /* menu bar */
      sw_fill(gg, 0, 0, w, h, 0xffeeeeee);
      sw_fill(gg, 0, h - 1, w, 1, 0xff7a7a7a);
      if (c->components) for (int32_t i = 0; i < jc_list_size(c->components); i++) {
        int64_t ch = jc_list_get(c->components, i);
        awt_comp *cc = comp_of(ch);
        swing_extra *cs = sw_of(ch);
        if (cs->selected) sw_fill(gg, cc->x, 1, cc->w, h - 2, 0xff3399ff);
        int32_t tc = cs->selected ? 0xffffffff : fg;
        if (cc->text) sw_text(gg, cc->text, cc->x + 8, (h - fh) / 2 + font_size_of(font) - 1, tc, font);
      }
      break;
    }
    case 24: { /* popup menu */
      sw_fill(gg, 0, 0, w, h, 0xfff8f8f8);
      sw_frame(gg, 0, 0, w, h, 0xff7a7a7a);
      if (c->components) for (int32_t i = 0; i < jc_list_size(c->components); i++) {
        int64_t ch = jc_list_get(c->components, i);
        awt_comp *cc = comp_of(ch);
        int32_t y = i * 20;
        if (cc->text) sw_text(gg, cc->text, 8, y + 15, fg, font);
        if (y + 20 < h) sw_fill(gg, 1, y + 19, w - 2, 1, 0xffe0e0e0);
      }
      break;
    }
    case 25: { /* toolbar */
      sw_fill(gg, 0, 0, w, h, bg);
      sw_frame(gg, 0, 0, w, h, 0xffc0c0c0);
      break;
    }
    case 26: case 27: case 28: { /* frames/dialogs/windows */
      sw_fill(gg, 0, 0, w, h, bg);
      break;
    }
    case 30: { /* JPanel */
      /* background already filled when opaque */
      break;
    }
    default: break;
  }
}

static void sw_paint_child(int64_t child, int64_t g);

static void sw_paint_children(int64_t o, int64_t g) {
  awt_comp *c = comp_of(o);
  swing_extra *s = sw_of(o);
  int k = sw_kind(o);
  awt_graphics *gg = gfx_of(g);
  (void)gg;
  sw_layout(o);
  if (k == 26 || k == 27 || k == 28) {
    if (s->jmenuBar && comp_of(s->jmenuBar)->visible) {
      int64_t cg = sw_sub_graphics(g, 0, 0, c->w, 20);
      sw_paint_child(s->jmenuBar, cg);
    }
    int32_t my = s->jmenuBar && comp_of(s->jmenuBar)->visible ? 20 : 0;
    if (s->contentPane) {
      int64_t cg = sw_sub_graphics(g, 0, my, c->w, c->h - my);
      sw_paint_child(s->contentPane, cg);
    }
    if (c->components) for (int32_t i = 0; i < jc_list_size(c->components); i++) {
      int64_t ch = jc_list_get(c->components, i);
      awt_comp *cc = comp_of(ch);
      if (!cc->visible) continue;
      int64_t cg = sw_sub_graphics(g, cc->x, cc->y, cc->w, cc->h);
      sw_paint_child(ch, cg);
    }
    return;
  }
  if (k == 15) {
    int64_t vp = s->viewport;
    if (vp) {
      awt_comp *vc = comp_of(vp);
      int64_t cg = sw_sub_graphics(g, 0, 0, vc->w, vc->h);
      sw_paint_child(vp, cg);
    }
    int64_t bars[2] = {s->left, s->right};
    for (int i = 0; i < 2; i++) if (bars[i]) {
      awt_comp *bc = comp_of(bars[i]);
      if (!bc->visible) continue;
      int64_t cg = sw_sub_graphics(g, bc->x, bc->y, bc->w, bc->h);
      sw_paint_child(bars[i], cg);
    }
    return;
  }
  if (k == 16) {
    if (s->view) {
      awt_comp *vc = comp_of(s->view);
      int64_t cg = sw_sub_graphics(g, vc->x, vc->y, vc->w, vc->h);
      sw_paint_child(s->view, cg);
    }
    return;
  }
  if (k == 21) {
    int32_t n = s->tabs ? jc_list_size(s->tabs) : 0;
    if (s->selectedTab >= 0 && s->selectedTab < n) {
      int64_t ch = jc_list_get(s->tabs, s->selectedTab);
      awt_comp *cc = comp_of(ch);
      int64_t cg = sw_sub_graphics(g, cc->x, cc->y, cc->w, cc->h);
      sw_paint_child(ch, cg);
    }
    return;
  }
  if (k == 22) {
    int64_t kids[2] = {s->left, s->right};
    for (int i = 0; i < 2; i++) if (kids[i]) {
      awt_comp *cc = comp_of(kids[i]);
      if (!cc->visible) continue;
      int64_t cg = sw_sub_graphics(g, cc->x, cc->y, cc->w, cc->h);
      sw_paint_child(kids[i], cg);
    }
    return;
  }
  if (k == 23) return; /* menu bar paints menus itself */
  if (k == 24) return;
  if (k == 5 || k == 6 || k == 7) return;
  if (c->components) {
    for (int32_t i = 0; i < jc_list_size(c->components); i++) {
      int64_t ch = jc_list_get(c->components, i);
      awt_comp *cc = comp_of(ch);
      if (!cc->visible) continue;
      if (cc->x >= c->w || cc->y >= c->h || cc->w <= 0 || cc->h <= 0) continue;
      int64_t cg = sw_sub_graphics(g, cc->x, cc->y, cc->w, cc->h);
      sw_paint_child(ch, cg);
    }
  }
}

static void sw_send_border(int64_t o, int64_t g, int32_t x, int32_t y, int32_t w, int32_t h) {
  sw_border_rect(o, g, x, y, w, h);
}

static void sw_paint_tree(int64_t o, int64_t g);

static void sw_paint_child(int64_t child, int64_t g) {
  awt_comp *c = comp_of(child);
  if (!c->visible || !g) return;
  void *fn = jc_reflect_method_fn(jc_class_of(child), "paint", "(Ljava/awt/Graphics;)V");
  if (fn) {
    int64_t argv[2] = {child, g};
    int64_t out = 0;
    jc_call_with_loader_caught(jc_class_of(child), fn, argv, 2, &out);
    return;
  }
  sw_paint_tree(child, g);
}

static void sw_paint_tree(int64_t o, int64_t g) {
  if (!o || !g) return;
  awt_comp *c = comp_of(o);
  if (!c->visible) return;
  awt_graphics *gg = gfx_of(g);
  if (!gg || !gg->pix) return;
  awt_graphics saved = *gg;
  int k = sw_kind(o);
  /* custom paintComponent override */
  void *fn = jc_reflect_method_fn(jc_class_of(o), "paintComponent", "(Ljava/awt/Graphics;)V");
  if (fn) {
    int64_t argv[2] = {o, g};
    int64_t out = 0;
    jc_call_with_loader_caught(jc_class_of(o), fn, argv, 2, &out);
  } else {
    sw_paint_default(o, g);
  }
  sw_send_border(o, g, 0, 0, c->w, c->h);
  sw_paint_children(o, g);
  *gg = saved;
}

/* ------------------------------------------------------------ dispatch */
static void sw_init_jc(int64_t o, int container, int light) {
  comp_init(o, container, light);
  swing_extra *s = sw_of(o);
  awt_comp *c = comp_of(o);
  c->swing = s;
  if (c->bg) *(int32_t *)((char *)(intptr_t)c->bg + 8) = 0xffeeeeee;
  if (c->fg) *(int32_t *)((char *)(intptr_t)c->fg + 8) = 0xff000000;
  c->opaque = container ? 1 : 0;
}

static int64_t sw_new_flow(void) {
  int64_t lo = new_obj("java/awt/FlowLayout");
  awt_layout *l = layout_of(lo);
  memset(l, 0, sizeof(*l));
  l->a = 1; l->c = 5; l->d = 5;
  return lo;
}
static int64_t sw_new_border_layout(int32_t hgap, int32_t vgap) {
  int64_t lo = new_obj("java/awt/BorderLayout");
  awt_layout *l = layout_of(lo);
  memset(l, 0, sizeof(*l));
  l->map = new_map();
  l->c = hgap; l->d = vgap;
  return lo;
}
static int64_t sw_new_box_layout(int64_t target, int32_t axis) {
  int64_t lo = new_obj("java/awt/BoxLayout");
  awt_layout *l = layout_of(lo);
  memset(l, 0, sizeof(*l));
  l->target = target; l->a = axis;
  return lo;
}

static int64_t sw_content_pane(int64_t o) {
  swing_extra *s = sw_of(o);
  if (!s->contentPane) {
    int64_t cp = new_obj("javax/swing/JPanel");
    sw_init_jc(cp, 1, 1);
    comp_of(cp)->layout = sw_new_border_layout(0, 0);
    comp_of(cp)->parent = o;
    s->contentPane = cp;
  }
  return s->contentPane;
}

static void sw_action_apply(int64_t o, int64_t action) {
  if (!action) return;
  swing_extra *s = sw_of(o);
  int64_t v = 0;
  int64_t key = S("Name");
  if (sw_class_is(action, "javax/swing/AbstractAction")) {
    sw_action_obj *a = sw_action_of(action);
    v = jc_map_get(a->values, key);
  } else {
    int64_t av[1] = {key};
    v = call_cb(action, "javax/swing/Action", "getValue", "(Ljava/lang/String;)Ljava/lang/Object;", av, 1, NULL);
  }
  if (v) comp_of(o)->text = sw_obj_str(v);
  key = S("ActionCommandKey");
  if (sw_class_is(action, "javax/swing/AbstractAction")) v = jc_map_get(sw_action_of(action)->values, key);
  else { int64_t av[1] = {key}; v = call_cb(action, "javax/swing/Action", "getValue", "(Ljava/lang/String;)Ljava/lang/Object;", av, 1, NULL); }
  if (v) comp_of(o)->actionCommand = sw_obj_str(v);
  comp_add_listener(o, "java/awt/event/ActionListener", action);
  s->icon = 0;
}

static int64_t sw_group_of(int64_t g) {
  return (int64_t)(intptr_t)state8(g, sizeof(sw_group_obj));
}

static void sw_radio_select(int64_t o, int32_t val) {
  swing_extra *s = sw_of(o);
  if (!val || !s->buttonGroup) return;
  sw_group_obj *g = (sw_group_obj *)sw_group_of(s->buttonGroup);
  if (!g->buttons) return;
  for (int32_t i = 0; i < jc_list_size(g->buttons); i++) {
    int64_t b = jc_list_get(g->buttons, i);
    if (b == o) continue;
    swing_extra *bs = sw_of(b);
    if (bs->selected) {
      bs->selected = 0;
      sw_fire_item(b, 0);
    }
  }
  g->selected = o;
}

static void sw_set_selected(int64_t o, int32_t val, int fire) {
  swing_extra *s = sw_of(o);
  int old = s->selected;
  s->selected = val ? 1 : 0;
  if (val) sw_radio_select(o, 1);
  if (s->buttonModel) {
    sw_button_model *m = (sw_button_model *)state8(s->buttonModel, sizeof(sw_button_model));
    m->selected = s->selected;
  }
  if (fire && old != s->selected) {
    sw_fire_item(o, s->selected);
    sw_fire_change(o);
  }
}

static void sw_do_click(int64_t o) {
  swing_extra *s = sw_of(o);
  int k = sw_kind(o);
  s->pressed = 1;
  if (k == 2 || k == 3 || k == 4 || k == 6 || k == 7) {
    sw_set_selected(o, !s->selected, 1);
  }
  s->pressed = 0;
  sw_fire_action(o, 0);
}

static int64_t sw_combo_list(int64_t o) {
  swing_extra *s = sw_of(o);
  awt_comp *c = comp_of(o);
  if (s->listModel) return sw_list_ensure(s->listModel);
  if (!c->items) c->items = new_list();
  return c->items;
}
static int32_t sw_combo_count(int64_t o) {
  swing_extra *s = sw_of(o);
  if (s->listModel) return (int32_t)sw_model_size(s->listModel);
  return comp_of(o)->items ? jc_list_size(comp_of(o)->items) : 0;
}
static int64_t sw_combo_at(int64_t o, int32_t i) {
  swing_extra *s = sw_of(o);
  if (s->listModel) return sw_model_get(s->listModel, i);
  int64_t l = comp_of(o)->items;
  if (!l || i < 0 || i >= jc_list_size(l)) return 0;
  return jc_list_get(l, i);
}

static int64_t sw_list_new_array(int32_t *vals, int32_t n) {
  int64_t arr = (int64_t)(intptr_t)jc_newarray(jc_class_for_name("[I"), n, 4);
  for (int32_t i = 0; i < n; i++) arr_i_set(arr, i, vals[i]);
  return arr;
}

static void sw_fire_adjust(int64_t o, int32_t type) {
  int64_t ev = new_obj("java/awt/event/AdjustmentEvent");
  awt_event *e = ev_of(ev);
  e->source = o; e->id = 601; e->adjustmentType = type;
  e->x = comp_of(o)->scrollValue;
  e->when = (int64_t)time(NULL) * 1000;
  jc_evt_init(ev, o);
  dispatch_event_obj(ev);
}

static int64_t sw_default_list_init(int64_t o) {
  sw_list_model *m = sw_list_model_of(o);
  m->selectedIndex = -1;
  m->items = new_list();
  m->selectedItem = 0;
  return o;
}

static int64_t sw_table_model_list(int64_t o) {
  sw_table_model *m = sw_table_model_of(o);
  return m->cols;
}

static int64_t sw_init_table_model(int64_t o, int64_t cols, int64_t rows) {
  sw_table_model *m = sw_table_model_of(o);
  m->cols = cols; m->rows = rows;
  return o;
}

static int64_t sw_init_viewport(int64_t o) {
  sw_init_jc(o, 1, 1);
  awt_comp *c = comp_of(o);
  c->opaque = 1;
  return o;
}

static int64_t sw_scroll_viewport(int64_t o) {
  swing_extra *s = sw_of(o);
  if (!s->viewport) {
    int64_t vp = new_obj("javax/swing/JViewport");
    sw_init_viewport(vp);
    comp_of(vp)->parent = o;
    s->viewport = vp;
  }
  return s->viewport;
}

static int64_t sw_ui_defaults_obj(void) {
  static int64_t d = 0;
  if (!d) {
    d = new_obj("javax/swing/UIDefaults");
    jc_map_init(d);
  }
  return d;
}

static int64_t sw_make_border_insets(int32_t top, int32_t left, int32_t bottom, int32_t right) {
  int64_t i = new_obj("java/awt/Insets");
  *(int64_t *)((char *)(intptr_t)i + 8) = top;
  *(int64_t *)((char *)(intptr_t)i + 16) = left;
  *(int64_t *)((char *)(intptr_t)i + 24) = bottom;
  *(int64_t *)((char *)(intptr_t)i + 32) = right;
  return i;
}

static int64_t swing_dispatch(int32_t op, int64_t o,
                              int64_t a0, int64_t a1, int64_t a2, int64_t a3,
                              int64_t a4, int64_t a5, int64_t a6, int64_t a7,
                              int64_t a8, int64_t a9, int64_t a10, int64_t a11,
                              int64_t a12, int64_t a13) {
  (void)a7;(void)a8;(void)a9;(void)a10;(void)a11;(void)a12;(void)a13;
  switch (op) {
    /* ---------------- JComponent */
    case SWING_JComponent_init:
      sw_init_jc(o, 1, 1);
      comp_of(o)->opaque = 0;
      return 0;
    case SWING_JComponent_setBorder: sw_of(o)->border = a0; return 0;
    case SWING_JComponent_getBorder: return sw_of(o)->border;
    case SWING_JComponent_setOpaque: comp_of(o)->opaque = a0 ? 1 : 0; sw_of(o)->opaqueSet = 1; return 0;
    case SWING_JComponent_isOpaque: return comp_of(o)->opaque;
    case SWING_JComponent_setDoubleBuffered: sw_of(o)->doubleBuffered = a0 ? 1 : 0; return 0;
    case SWING_JComponent_isDoubleBuffered: return sw_of(o)->doubleBuffered;
    case SWING_JComponent_setToolTipText: sw_of(o)->toolTip = a0; return 0;
    case SWING_JComponent_getToolTipText:
    case SWING_JComponent_getToolTipText_2: return sw_of(o)->toolTip;
    case SWING_JComponent_getInsets: {
      int32_t t,l,b,r;
      sw_border_insets(sw_of(o)->border, &t, &l, &b, &r);
      return sw_make_border_insets(t,l,b,r);
    }
    case SWING_JComponent_getInsets_2: {
      int32_t t,l,b,r;
      sw_border_insets(sw_of(o)->border, &t, &l, &b, &r);
      if (!a0) a0 = new_obj("java/awt/Insets");
      *(int64_t *)((char *)(intptr_t)a0 + 8) = t;
      *(int64_t *)((char *)(intptr_t)a0 + 16) = l;
      *(int64_t *)((char *)(intptr_t)a0 + 24) = b;
      *(int64_t *)((char *)(intptr_t)a0 + 32) = r;
      return a0;
    }
    case SWING_JComponent_paint:
    case SWING_JComponent_paintAll:
    case SWING_JComponent_print:
    case SWING_JComponent_printAll:
    case SWING_JComponent_update:
      sw_paint_tree(o, a0);
      return 0;
    case SWING_JComponent_paintComponent:
    case SWING_JComponent_printComponent:
      sw_paint_default(o, a0);
      return 0;
    case SWING_JComponent_paintBorder:
    case SWING_JComponent_printBorder:
      sw_send_border(o, a0, 0, 0, comp_of(o)->w, comp_of(o)->h);
      return 0;
    case SWING_JComponent_paintChildren:
    case SWING_JComponent_printChildren:
      sw_paint_children(o, a0);
      return 0;
    case SWING_JComponent_repaint:
    case SWING_JComponent_repaint_2:
    case SWING_JComponent_repaint_3:
    case SWING_JComponent_paintImmediately:
      awt_native_mark_dirty(o);
      return 0;
    case SWING_JComponent_getPreferredSize: return new_dim(sw_pref_w_impl(o), sw_pref_h_impl(o));
    case SWING_JComponent_getMinimumSize: return new_dim(sw_pref_w_impl(o), sw_pref_h_impl(o));
    case SWING_JComponent_getMaximumSize: return new_dim(32767, 32767);
    case SWING_JComponent_getAlignmentX: return f_bits(sw_of(o)->alignX);
    case SWING_JComponent_getAlignmentY: return f_bits(sw_of(o)->alignY);
    case SWING_JComponent_setAlignmentX: sw_of(o)->alignX = bits_f(a0); return 0;
    case SWING_JComponent_setAlignmentY: sw_of(o)->alignY = bits_f(a0); return 0;
    case SWING_JComponent_setAutoscrolls: sw_of(o)->autoscrolls = a0 ? 1 : 0; return 0;
    case SWING_JComponent_getAutoscrolls: return sw_of(o)->autoscrolls;
    case SWING_JComponent_setRequestFocusEnabled: sw_of(o)->requestFocusEnabled = a0 ? 1 : 0; return 0;
    case SWING_JComponent_isRequestFocusEnabled: return sw_of(o)->requestFocusEnabled ? 1 : 1;
    case SWING_JComponent_setFocusTraversalKeysEnabled: sw_of(o)->focusTraversal = a0 ? 1 : 0; return 0;
    case SWING_JComponent_getFocusTraversalKeysEnabled: return sw_of(o)->focusTraversal;
    case SWING_JComponent_getClientProperty: {
      swing_extra *s = sw_of(o);
      if (!s->props) s->props = new_map();
      return jc_map_get(s->props, a0);
    }
    case SWING_JComponent_putClientProperty: {
      swing_extra *s = sw_of(o);
      if (!s->props) s->props = new_map();
      jc_map_put(s->props, a0, a1);
      return 0;
    }
    case SWING_JComponent_setName: comp_of(o)->name = a0; return 0;
    case SWING_JComponent_setVisible:
      awt_dispatch(AWT_Component_setVisible, o, a0, 0,0,0,0,0,0,0,0,0,0,0,0,0);
      return 0;
    case SWING_JComponent_getVisibleRect:
      return new_rect(0, 0, comp_of(o)->w, comp_of(o)->h);
    case SWING_JComponent_scrollRectToVisible: return 0;
    case SWING_JComponent_getActionMap: {
      swing_extra *s = sw_of(o);
      if (!s->actionMap) s->actionMap = new_obj("javax/swing/ActionMap");
      return s->actionMap;
    }
    case SWING_JComponent_setActionMap: sw_of(o)->actionMap = a0; return 0;
    case SWING_JComponent_getInputMap: {
      swing_extra *s = sw_of(o);
      if (!s->inputMap) s->inputMap = new_obj("javax/swing/InputMap");
      return s->inputMap;
    }
    case SWING_JComponent_setInputMap: sw_of(o)->inputMap = a1; return 0;

    /* ---------------- JPanel / roots */
    case SWING_JPanel_init:
    case SWING_JPanel_init_2:
    case SWING_JPanel_init_3:
      sw_init_jc(o, 1, 1);
      comp_of(o)->opaque = 1;
      comp_of(o)->layout = (op == SWING_JPanel_init) ? sw_new_flow() : a0;
      return 0;
    case SWING_JPanel_setUI: sw_of(o)->ui = a0; return 0;
    case SWING_JPanel_getUI: return sw_of(o)->ui;
    case SWING_JRootPane_init:
      sw_init_jc(o, 1, 1);
      comp_of(o)->opaque = 0;
      return 0;

    /* ---------------- JFrame */
    case SWING_JFrame_init:
    case SWING_JFrame_init_2:
    case SWING_JFrame_init_3:
    case SWING_JFrame_init_4: {
      if (is_headless()) { throw_headless(); return 0; }
      comp_init(o, 1, 0);
      swing_extra *s = sw_of(o);
      awt_comp *c = comp_of(o);
      if (c->bg) *(int32_t *)((char *)(intptr_t)c->bg + 8) = 0xffeeeeee;
      c->resizable = 1; c->displayable = 1; c->showing = 0; c->visible = 0; c->opaque = 0;
      c->title = (op == SWING_JFrame_init_2 || op == SWING_JFrame_init_4) ? a0 : S("");
      c->layout = sw_new_border_layout(0, 0);
      s->defaultClose = 3;
      s->contentPane = 0;
      sw_content_pane(o);
      return 0;
    }
    case SWING_JFrame_getContentPane:
    case SWING_JDialog_getContentPane:
    case SWING_JWindow_getContentPane:
      return sw_content_pane(o);
    case SWING_JFrame_setContentPane:
    case SWING_JDialog_setContentPane:
    case SWING_JWindow_setContentPane:
      sw_of(o)->contentPane = a0;
      if (a0) comp_of(a0)->parent = o;
      return 0;
    case SWING_JFrame_getLayeredPane: {
      swing_extra *s = sw_of(o);
      if (!s->layeredPane) s->layeredPane = new_obj("javax/swing/JLayeredPane");
      return s->layeredPane;
    }
    case SWING_JFrame_setLayeredPane: sw_of(o)->layeredPane = a0; return 0;
    case SWING_JFrame_getGlassPane: return sw_of(o)->glassPane;
    case SWING_JFrame_setGlassPane: sw_of(o)->glassPane = a0; return 0;
    case SWING_JFrame_getRootPane: {
      swing_extra *s = sw_of(o);
      if (!s->rootPane) s->rootPane = new_obj("javax/swing/JRootPane");
      return s->rootPane;
    }
    case SWING_JFrame_setJMenuBar:
    case SWING_JDialog_setJMenuBar:
      sw_of(o)->jmenuBar = a0;
      if (a0) comp_of(a0)->parent = o;
      return 0;
    case SWING_JFrame_getJMenuBar:
    case SWING_JDialog_getJMenuBar:
      return sw_of(o)->jmenuBar;
    case SWING_JFrame_setDefaultCloseOperation:
    case SWING_JDialog_setDefaultCloseOperation:
      sw_of(o)->defaultClose = (int32_t)a0; return 0;
    case SWING_JFrame_getDefaultCloseOperation:
    case SWING_JDialog_getDefaultCloseOperation:
      return sw_of(o)->defaultClose;
    case SWING_JFrame_setVisible: {
      if (is_headless()) { throw_headless(); return 0; }
      awt_dispatch(AWT_Component_setVisible, o, a0, 0,0,0,0,0,0,0,0,0,0,0,0,0);
      return 0;
    }
    case SWING_JFrame_add:
    case SWING_JFrame_add_2:
    case SWING_JDialog_add:
    case SWING_JDialog_add_2:
    case SWING_JWindow_add: {
      int64_t cp = sw_content_pane(o);
      if (op == SWING_JFrame_add_2 || op == SWING_JDialog_add_2)
        awt_dispatch(AWT_Container_add_3, cp, a0, a1, 0,0,0,0,0,0,0,0,0,0,0,0);
      else
        awt_dispatch(AWT_Container_add, cp, a0, 0,0,0,0,0,0,0,0,0,0,0,0,0);
      return (op == SWING_JFrame_add || op == SWING_JDialog_add || op == SWING_JWindow_add) ? a0 : 0;
    }
    case SWING_JFrame_remove: {
      int64_t cp = sw_content_pane(o);
      awt_dispatch(AWT_Container_remove, cp, a0, 0,0,0,0,0,0,0,0,0,0,0,0,0);
      return 0;
    }
    case SWING_JFrame_removeAll:
    case SWING_JDialog_removeAll:
    case SWING_JWindow_removeAll: {
      int64_t cp = sw_content_pane(o);
      awt_dispatch(AWT_Container_removeAll, cp, 0,0,0,0,0,0,0,0,0,0,0,0,0,0);
      awt_dispatch(AWT_Container_removeAll, o, 0,0,0,0,0,0,0,0,0,0,0,0,0,0);
      return 0;
    }
    case SWING_JFrame_setLayout: {
      comp_of(o)->layout = a0;
      int64_t cp = sw_content_pane(o);
      comp_of(cp)->layout = a0;
      return 0;
    }
    case SWING_JFrame_getLayout: {
      int64_t cp = sw_content_pane(o);
      return comp_of(cp)->layout;
    }
    case SWING_JFrame_doLayout:
    case SWING_JDialog_doLayout:
    case SWING_JWindow_doLayout:
      sw_layout(o); return 0;
    case SWING_JFrame_pack:
    case SWING_JDialog_pack:
    case SWING_JWindow_pack: {
      int64_t cp = sw_content_pane(o);
      int32_t w = sw_pref_w_impl(cp);
      int32_t h = sw_pref_h_impl(cp);
      if (sw_of(o)->jmenuBar) h += 20;
      awt_comp *c = comp_of(o);
      c->w = w > 0 ? w : 200; c->h = h > 0 ? h : 120;
      sw_layout(o);
      awt_native_bounds_changed(o);
      return 0;
    }
    case SWING_JFrame_getPreferredSize: {
      int32_t wp = 0, hp = 0;
      int64_t cp = sw_content_pane(o);
      wp = sw_pref_w_impl(cp); hp = sw_pref_h_impl(cp);
      if (sw_of(o)->jmenuBar) hp += 20;
      return new_dim(wp, hp);
    }

    /* ---------------- JDialog / JWindow */
    case SWING_JDialog_init:
    case SWING_JDialog_init_2:
    case SWING_JDialog_init_3:
    case SWING_JDialog_init_4:
    case SWING_JDialog_init_5:
    case SWING_JDialog_init_6:
    case SWING_JDialog_init_7:
    case SWING_JDialog_init_8:
    case SWING_JDialog_init_9:
    case SWING_JDialog_init_10:
    case SWING_JDialog_init_11: {
      if (is_headless()) { throw_headless(); return 0; }
      comp_init(o, 1, 0);
      swing_extra *s = sw_of(o);
      awt_comp *c = comp_of(o);
      if (c->bg) *(int32_t *)((char *)(intptr_t)c->bg + 8) = 0xffeeeeee;
      c->resizable = 1; c->displayable = 1; c->showing = 0; c->visible = 0; c->opaque = 0;
      c->layout = sw_new_border_layout(0, 0);
      s->defaultClose = 0;
      if (op == SWING_JDialog_init_3) c->modal = (int32_t)a1;
      if (op == SWING_JDialog_init_4 || op == SWING_JDialog_init_5 || op == SWING_JDialog_init_7 ||
          op == SWING_JDialog_init_8 || op == SWING_JDialog_init_10 || op == SWING_JDialog_init_11)
        c->title = a1 ? a1 : S("");
      if (op == SWING_JDialog_init_5 || op == SWING_JDialog_init_8 || op == SWING_JDialog_init_11)
        c->modal = (int32_t)a2;
      s->contentPane = 0;
      sw_content_pane(o);
      return 0;
    }
    case SWING_JWindow_init:
    case SWING_JWindow_init_2:
    case SWING_JWindow_init_3:
    case SWING_JWindow_init_4: {
      if (is_headless()) { throw_headless(); return 0; }
      comp_init(o, 1, 0);
      awt_comp *c = comp_of(o);
      if (c->bg) *(int32_t *)((char *)(intptr_t)c->bg + 8) = 0xffeeeeee;
      c->displayable = 1; c->showing = 0; c->visible = 0; c->opaque = 0;
      c->layout = sw_new_border_layout(0, 0);
      sw_of(o)->contentPane = 0;
      sw_content_pane(o);
      return 0;
    }

    /* ---------------- Box / Filler */
    case SWING_Box_init:
    case SWING_Box_init_2:
      sw_init_jc(o, 1, 1);
      comp_of(o)->layout = sw_new_box_layout(o, op == SWING_Box_init ? 0 : (int32_t)a0);
      return 0;
    case SWING_Box_Filler_init:
    case SWING_Box_Filler_init_2:
    case SWING_Box_Filler_init_3: {
      sw_init_jc(o, 0, 1);
      awt_comp *c = comp_of(o);
      if (op == SWING_Box_Filler_init_2 && a0) {
        comp_of(o)->prefSet = 1; c->prefW = dim_w(a0); c->prefH = dim_h(a0);
      } else if (op == SWING_Box_Filler_init_3) {
        if (a1) { c->prefSet = 1; c->prefW = dim_w(a1); c->prefH = dim_h(a1); }
      }
      return 0;
    }
    case SWING_Box_Filler_changeShape:
      if (a1) { comp_of(o)->prefSet = 1; comp_of(o)->prefW = dim_w(a1); comp_of(o)->prefH = dim_h(a1); }
      return 0;
    case SWING_Box_createHorizontalBox:
    case SWING_Box_createVerticalBox: {
      int64_t b = new_obj("javax/swing/Box");
      sw_init_jc(b, 1, 1);
      comp_of(b)->layout = sw_new_box_layout(b, op == SWING_Box_createHorizontalBox ? 0 : 1);
      return b;
    }
    case SWING_Box_createHorizontalStrut:
    case SWING_Box_createVerticalStrut: {
      int64_t f = new_obj("javax/swing/Box$Filler");
      sw_init_jc(f, 0, 1);
      awt_comp *c = comp_of(f);
      c->prefSet = 1;
      if (op == SWING_Box_createHorizontalStrut) { c->prefW = (int32_t)a0; c->prefH = 0; }
      else { c->prefW = 0; c->prefH = (int32_t)a0; }
      return f;
    }
    case SWING_Box_createRigidArea: {
      int64_t f = new_obj("javax/swing/Box$Filler");
      sw_init_jc(f, 0, 1);
      awt_comp *c = comp_of(f);
      c->prefSet = 1;
      if (a0) { c->prefW = dim_w(a0); c->prefH = dim_h(a0); }
      return f;
    }
    case SWING_Box_createGlue:
    case SWING_Box_createHorizontalGlue:
    case SWING_Box_createVerticalGlue: {
      int64_t f = new_obj("javax/swing/Box$Filler");
      sw_init_jc(f, 0, 1);
      awt_comp *c = comp_of(f);
      c->prefSet = 1;
      if (op == SWING_Box_createHorizontalGlue) { c->prefW = 0; c->prefH = 0; }
      else if (op == SWING_Box_createVerticalGlue) { c->prefW = 0; c->prefH = 0; }
      else { c->prefW = 0; c->prefH = 0; }
      return f;
    }
    case SWING_Box_setGlue: return 0;

    /* ---------------- JViewport */
    case SWING_JViewport_init:
    case SWING_JViewport_init_2:
      sw_init_viewport(o);
      if (op == SWING_JViewport_init_2) sw_of(o)->view = a0;
      return 0;
    case SWING_JViewport_getView: return sw_of(o)->view;
    case SWING_JViewport_setView:
      sw_of(o)->view = a0;
      if (a0) comp_of(a0)->parent = o;
      return 0;
    case SWING_JViewport_getViewPosition: return new_point(sw_of(o)->posX, sw_of(o)->posY);
    case SWING_JViewport_setViewPosition: {
      swing_extra *s = sw_of(o);
      s->posX = point_x(a0); s->posY = point_y(a0);
      sw_layout_viewport(o);
      return 0;
    }
    case SWING_JViewport_getViewSize: return new_dim(sw_of(o)->viewW, sw_of(o)->viewH);
    case SWING_JViewport_setViewSize:
      if (a0) { sw_of(o)->viewW = dim_w(a0); sw_of(o)->viewH = dim_h(a0); }
      return 0;
    case SWING_JViewport_getExtentSize: return new_dim(comp_of(o)->w, comp_of(o)->h);
    case SWING_JViewport_scrollRectToVisible: {
      swing_extra *s = sw_of(o);
      if (a0) {
        int32_t x,y,w,h; rect_get_i(a0,&x,&y,&w,&h);
        if (x < s->posX) s->posX = x;
        if (y < s->posY) s->posY = y;
        if (x + w > s->posX + comp_of(o)->w) s->posX = x + w - comp_of(o)->w;
        if (y + h > s->posY + comp_of(o)->h) s->posY = y + h - comp_of(o)->h;
        sw_layout_viewport(o);
      }
      return 0;
    }
    case SWING_JViewport_getViewRect:
      return new_rect(sw_of(o)->posX, sw_of(o)->posY, comp_of(o)->w, comp_of(o)->h);
    case SWING_JViewport_doLayout: sw_layout_viewport(o); return 0;

    /* ---------------- JToolBar */
    case SWING_JToolBar_init:
    case SWING_JToolBar_init_2:
      sw_init_jc(o, 1, 1);
      comp_of(o)->orientation = op == SWING_JToolBar_init_2 ? (int32_t)a0 : 0;
      sw_of(o)->floatable = 1;
      return 0;
    case SWING_JToolBar_add:
      awt_dispatch(AWT_Container_add, o, a0, 0,0,0,0,0,0,0,0,0,0,0,0,0);
      return a0;
    case SWING_JToolBar_addSeparator: return 0;
    case SWING_JToolBar_getOrientation: return comp_of(o)->orientation;
    case SWING_JToolBar_setOrientation: comp_of(o)->orientation = (int32_t)a0; return 0;
    case SWING_JToolBar_getComponentAtIndex: {
      awt_comp *c = comp_of(o);
      if (!c->components || a0 < 0 || a0 >= jc_list_size(c->components)) return 0;
      return jc_list_get(c->components, (int32_t)a0);
    }
    case SWING_JToolBar_getComponentIndex: {
      awt_comp *c = comp_of(o);
      if (!c->components) return -1;
      for (int32_t i = 0; i < jc_list_size(c->components); i++)
        if (jc_list_get(c->components, i) == a0) return i;
      return -1;
    }
    case SWING_JToolBar_isFloatable: return sw_of(o)->floatable;
    case SWING_JToolBar_setFloatable: sw_of(o)->floatable = a0 ? 1 : 0; return 0;
    case SWING_JToolBar_doLayout: sw_layout(o); return 0;

    /* ---------------- AbstractButton */
    case SWING_AbstractButton_init:
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 1;
      sw_of(o)->borderPainted = 1;
      sw_of(o)->focusPainted = 1;
      sw_of(o)->contentAreaFilled = 1;
      sw_of(o)->rolloverEnabled = 1;
      sw_of(o)->horizontalAlignment = 0;
      sw_of(o)->verticalAlignment = 0;
      return 0;
    case SWING_AbstractButton_setText: comp_of(o)->text = a0; return 0;
    case SWING_AbstractButton_getText: return comp_of(o)->text ? comp_of(o)->text : S("");
    case SWING_AbstractButton_setActionCommand: comp_of(o)->actionCommand = a0; return 0;
    case SWING_AbstractButton_getActionCommand: {
      awt_comp *c = comp_of(o);
      return c->actionCommand ? c->actionCommand : (c->text ? c->text : S(""));
    }
    case SWING_AbstractButton_setMnemonic:
    case SWING_AbstractButton_setMnemonic_2:
      sw_of(o)->mnemonic = (int32_t)a0; return 0;
    case SWING_AbstractButton_getMnemonic: return sw_of(o)->mnemonic;
    case SWING_AbstractButton_setSelected: sw_set_selected(o, a0 ? 1 : 0, 1); return 0;
    case SWING_AbstractButton_isSelected: return sw_of(o)->selected;
    case SWING_AbstractButton_setEnabled:
      comp_of(o)->enabled = a0 ? 1 : 0; return 0;
    case SWING_AbstractButton_isEnabled: return comp_of(o)->enabled;
    case SWING_AbstractButton_doClick:
    case SWING_AbstractButton_doClick_2: sw_do_click(o); return 0;
    case SWING_AbstractButton_addActionListener: comp_add_listener(o, "java/awt/event/ActionListener", a0); return 0;
    case SWING_AbstractButton_removeActionListener: comp_remove_listener(o, "java/awt/event/ActionListener", a0); return 0;
    case SWING_AbstractButton_getActionListeners:
      return comp_get_listeners(o, "java/awt/event/ActionListener", "[Ljava/awt/event/ActionListener;");
    case SWING_AbstractButton_addItemListener: comp_add_listener(o, "java/awt/event/ItemListener", a0); return 0;
    case SWING_AbstractButton_removeItemListener: comp_remove_listener(o, "java/awt/event/ItemListener", a0); return 0;
    case SWING_AbstractButton_getItemListeners:
      return comp_get_listeners(o, "java/awt/event/ItemListener", "[Ljava/awt/event/ItemListener;");
    case SWING_AbstractButton_addChangeListener: comp_add_listener(o, "javax/swing/event/ChangeListener", a0); return 0;
    case SWING_AbstractButton_removeChangeListener: comp_remove_listener(o, "javax/swing/event/ChangeListener", a0); return 0;
    case SWING_AbstractButton_getChangeListeners:
      return comp_get_listeners(o, "javax/swing/event/ChangeListener", "[Ljavax/swing/event/ChangeListener;");
    case SWING_AbstractButton_setIcon: sw_of(o)->icon = a0; return 0;
    case SWING_AbstractButton_getIcon: return sw_of(o)->icon;
    case SWING_AbstractButton_setPressedIcon:
    case SWING_AbstractButton_setRolloverIcon:
    case SWING_AbstractButton_setDisabledIcon: return 0;
    case SWING_AbstractButton_setBorderPainted: sw_of(o)->borderPainted = a0 ? 1 : 0; return 0;
    case SWING_AbstractButton_isBorderPainted: return sw_of(o)->borderPainted;
    case SWING_AbstractButton_setFocusPainted: sw_of(o)->focusPainted = a0 ? 1 : 0; return 0;
    case SWING_AbstractButton_isFocusPainted: return sw_of(o)->focusPainted;
    case SWING_AbstractButton_setContentAreaFilled: sw_of(o)->contentAreaFilled = a0 ? 1 : 0; return 0;
    case SWING_AbstractButton_isContentAreaFilled: return sw_of(o)->contentAreaFilled;
    case SWING_AbstractButton_setMargin: sw_of(o)->margin = a0; return 0;
    case SWING_AbstractButton_getMargin: {
      int64_t m = sw_of(o)->margin;
      return m ? m : sw_make_border_insets(2, 4, 2, 4);
    }
    case SWING_AbstractButton_setHorizontalAlignment: sw_of(o)->horizontalAlignment = (int32_t)a0; return 0;
    case SWING_AbstractButton_getHorizontalAlignment: return sw_of(o)->horizontalAlignment;
    case SWING_AbstractButton_setVerticalAlignment: sw_of(o)->verticalAlignment = (int32_t)a0; return 0;
    case SWING_AbstractButton_getVerticalAlignment: return sw_of(o)->verticalAlignment;
    case SWING_AbstractButton_setHorizontalTextPosition: sw_of(o)->htextPos = (int32_t)a0; return 0;
    case SWING_AbstractButton_getHorizontalTextPosition: return sw_of(o)->htextPos;
    case SWING_AbstractButton_setVerticalTextPosition: sw_of(o)->vtextPos = (int32_t)a0; return 0;
    case SWING_AbstractButton_getVerticalTextPosition: return sw_of(o)->vtextPos;
    case SWING_AbstractButton_setRolloverEnabled: sw_of(o)->rolloverEnabled = a0 ? 1 : 0; return 0;
    case SWING_AbstractButton_isRolloverEnabled: return sw_of(o)->rolloverEnabled;
    case SWING_AbstractButton_setFocusable: comp_of(o)->focusable = a0 ? 1 : 0; return 0;
    case SWING_AbstractButton_getModel: {
      swing_extra *s = sw_of(o);
      if (!s->buttonModel) {
        int64_t m = new_obj("javax/swing/DefaultButtonModel");
        sw_button_model *bm = (sw_button_model *)state8(m, sizeof(sw_button_model));
        bm->owner = o; bm->enabled = comp_of(o)->enabled; bm->selected = s->selected;
        bm->actionCommand = comp_of(o)->actionCommand;
        s->buttonModel = m;
      }
      return s->buttonModel;
    }
    case SWING_AbstractButton_setModel: {
      sw_of(o)->buttonModel = a0;
      if (a0) {
        sw_button_model *bm = (sw_button_model *)state8(a0, sizeof(sw_button_model));
        bm->owner = o; bm->selected = sw_of(o)->selected;
      }
      return 0;
    }

    /* ---------------- Button constructors */
#define SW_BTN_COMMON() do { sw_init_jc(o, 0, 1); } while (0)
    case SWING_JButton_init:
      SW_BTN_COMMON(); comp_of(o)->text = S(""); return 0;
    case SWING_JButton_init_2:
      SW_BTN_COMMON(); comp_of(o)->text = a0; return 0;
    case SWING_JButton_init_3:
      SW_BTN_COMMON(); sw_action_apply(o, a0); return 0;
    case SWING_JButton_init_4:
      SW_BTN_COMMON(); sw_of(o)->icon = a0; return 0;
    case SWING_JButton_init_5:
      SW_BTN_COMMON(); comp_of(o)->text = a0; sw_of(o)->icon = a1; return 0;

#define SW_TOGGLE_INIT() do { sw_init_jc(o, 0, 1); comp_of(o)->opaque = 1; sw_of(o)->borderPainted = 1; sw_of(o)->focusPainted = 1; sw_of(o)->contentAreaFilled = 1; sw_of(o)->rolloverEnabled = 1; } while (0)
    case SWING_JToggleButton_init:
    case SWING_JCheckBox_init:
    case SWING_JRadioButton_init:
      SW_TOGGLE_INIT();
      if (op == SWING_JCheckBox_init || op == SWING_JRadioButton_init) comp_of(o)->opaque = 0;
      comp_of(o)->text = S("");
      return 0;
    case SWING_JToggleButton_init_2:
    case SWING_JCheckBox_init_2:
    case SWING_JRadioButton_init_2:
      SW_TOGGLE_INIT();
      if (op == SWING_JCheckBox_init_2 || op == SWING_JRadioButton_init_2) comp_of(o)->opaque = 0;
      comp_of(o)->text = a0; return 0;
    case SWING_JToggleButton_init_3:
    case SWING_JCheckBox_init_3:
    case SWING_JRadioButton_init_3:
      SW_TOGGLE_INIT();
      if (op == SWING_JCheckBox_init_3 || op == SWING_JRadioButton_init_3) comp_of(o)->opaque = 0;
      comp_of(o)->text = a0; sw_of(o)->selected = a1 ? 1 : 0; return 0;
    case SWING_JToggleButton_init_4:
    case SWING_JCheckBox_init_4:
    case SWING_JRadioButton_init_4:
      SW_TOGGLE_INIT();
      if (op == SWING_JCheckBox_init_4 || op == SWING_JRadioButton_init_4) comp_of(o)->opaque = 0;
      sw_of(o)->icon = a0; return 0;
    case SWING_JToggleButton_init_5:
    case SWING_JCheckBox_init_5:
    case SWING_JRadioButton_init_5:
      SW_TOGGLE_INIT();
      if (op == SWING_JCheckBox_init_5 || op == SWING_JRadioButton_init_5) comp_of(o)->opaque = 0;
      sw_of(o)->icon = a0; sw_of(o)->selected = a1 ? 1 : 0; return 0;
    case SWING_JToggleButton_init_6:
    case SWING_JCheckBox_init_6:
    case SWING_JRadioButton_init_6:
      SW_TOGGLE_INIT();
      if (op == SWING_JCheckBox_init_6 || op == SWING_JRadioButton_init_6) comp_of(o)->opaque = 0;
      comp_of(o)->text = a0; sw_of(o)->icon = a1; return 0;
    case SWING_JToggleButton_init_7:
    case SWING_JCheckBox_init_7:
    case SWING_JRadioButton_init_7:
      SW_TOGGLE_INIT();
      if (op == SWING_JCheckBox_init_7 || op == SWING_JRadioButton_init_7) comp_of(o)->opaque = 0;
      comp_of(o)->text = a0; sw_of(o)->icon = a1; sw_of(o)->selected = a2 ? 1 : 0; return 0;

    /* ---------------- JMenuItem / JMenu / popup items */
#define SW_MENUITEM_INIT() do { sw_init_jc(o, 0, 1); comp_of(o)->opaque = 0; sw_of(o)->borderPainted = 0; sw_of(o)->contentAreaFilled = 0; sw_of(o)->focusPainted = 0; } while (0)
    case SWING_JMenuItem_init: SW_MENUITEM_INIT(); comp_of(o)->text = S(""); return 0;
    case SWING_JMenuItem_init_2: SW_MENUITEM_INIT(); comp_of(o)->text = a0; return 0;
    case SWING_JMenuItem_init_3: SW_MENUITEM_INIT(); sw_action_apply(o, a0); return 0;
    case SWING_JMenuItem_init_4: SW_MENUITEM_INIT(); comp_of(o)->text = a0; sw_of(o)->icon = a1; return 0;
    case SWING_JMenuItem_init_5: SW_MENUITEM_INIT(); sw_of(o)->icon = a0; return 0;
    case SWING_JCheckBoxMenuItem_init:
    case SWING_JRadioButtonMenuItem_init:
      SW_MENUITEM_INIT(); comp_of(o)->text = S(""); return 0;
    case SWING_JCheckBoxMenuItem_init_2:
    case SWING_JRadioButtonMenuItem_init_2:
      SW_MENUITEM_INIT(); comp_of(o)->text = a0; return 0;
    case SWING_JCheckBoxMenuItem_init_3:
    case SWING_JRadioButtonMenuItem_init_3:
      SW_MENUITEM_INIT(); comp_of(o)->text = a0; sw_of(o)->selected = a1 ? 1 : 0; return 0;
    case SWING_JCheckBoxMenuItem_init_4:
    case SWING_JRadioButtonMenuItem_init_4:
      SW_MENUITEM_INIT(); sw_of(o)->icon = a0; return 0;
    case SWING_JCheckBoxMenuItem_init_5:
    case SWING_JRadioButtonMenuItem_init_5:
      SW_MENUITEM_INIT(); sw_of(o)->icon = a0; sw_of(o)->selected = a1 ? 1 : 0; return 0;
    case SWING_JCheckBoxMenuItem_init_6:
    case SWING_JRadioButtonMenuItem_init_6:
      SW_MENUITEM_INIT(); comp_of(o)->text = a0; sw_of(o)->icon = a1; return 0;
    case SWING_JCheckBoxMenuItem_init_7:
    case SWING_JRadioButtonMenuItem_init_7:
      SW_MENUITEM_INIT(); comp_of(o)->text = a0; sw_of(o)->icon = a1; sw_of(o)->selected = a2 ? 1 : 0; return 0;
    case SWING_JMenuItem_setAccelerator: sw_of(o)->accelerator = a0; return 0;
    case SWING_JMenuItem_getAccelerator: return sw_of(o)->accelerator;
    case SWING_JMenuItem_setArmed: sw_of(o)->armed = a0 ? 1 : 0; return 0;
    case SWING_JMenuItem_isArmed: return sw_of(o)->armed;
    case SWING_JMenuItem_setMenuDragEnabled: return 0;
    case SWING_JCheckBoxMenuItem_getState: return sw_of(o)->selected;
    case SWING_JCheckBoxMenuItem_setState: sw_set_selected(o, a0 ? 1 : 0, 1); return 0;

    case SWING_JMenu_init:
    case SWING_JMenu_init_2:
    case SWING_JMenu_init_3:
      SW_MENUITEM_INIT();
      comp_of(o)->text = op == SWING_JMenu_init ? S("") : a0;
      sw_of(o)->popupMenu = new_obj("javax/swing/JPopupMenu");
      sw_init_jc(sw_of(o)->popupMenu, 1, 1);
      comp_of(sw_of(o)->popupMenu)->opaque = 0;
      return 0;
    case SWING_JMenu_add:
    case SWING_JMenu_add_2:
    case SWING_JMenu_add_3: {
      awt_comp *c = comp_of(o);
      int64_t item = a0;
      if (op == SWING_JMenu_add_2) {
        item = new_obj("javax/swing/JMenuItem");
        comp_init(item, 0, 1);
        sw_of(item); comp_of(item)->opaque = 0; comp_of(item)->text = a0;
      } else if (op == SWING_JMenu_add_3) {
        item = new_obj("javax/swing/JMenuItem");
        comp_init(item, 0, 1);
        sw_of(item); comp_of(item)->opaque = 0; sw_action_apply(item, a0);
      }
      comp_of(item)->parent = o;
      if (!c->components) c->components = new_list();
      jc_list_add(c->components, item);
      return item;
    }
    case SWING_JMenu_addSeparator: return 0;
    case SWING_JMenu_insert:
    case SWING_JMenu_insert_2: {
      awt_comp *c = comp_of(o);
      if (!c->components) c->components = new_list();
      int64_t item = a0;
      if (op == SWING_JMenu_insert) {
        item = new_obj("javax/swing/JMenuItem");
        comp_init(item, 0, 1); sw_of(item); comp_of(item)->text = a0;
      }
      int32_t idx = (int32_t)a1;
      if (idx < 0 || idx > jc_list_size(c->components)) idx = jc_list_size(c->components);
      comp_of(item)->parent = o;
      jc_list_add_at(c->components, idx, item);
      return 0;
    }
    case SWING_JMenu_getItemCount:
    case SWING_JMenu_getMenuComponentCount:
      return comp_of(o)->components ? jc_list_size(comp_of(o)->components) : 0;
    case SWING_JMenu_getItem: {
      awt_comp *c = comp_of(o);
      int32_t i = (int32_t)a0;
      if (!c->components || i < 0 || i >= jc_list_size(c->components)) return 0;
      return jc_list_get(c->components, i);
    }
    case SWING_JMenu_getMenuComponent: {
      awt_comp *c = comp_of(o);
      int32_t i = (int32_t)a0;
      if (!c->components || i < 0 || i >= jc_list_size(c->components)) return 0;
      return jc_list_get(c->components, i);
    }
    case SWING_JMenu_removeAll: {
      awt_comp *c = comp_of(o);
      if (c->components) jc_list_clear(c->components);
      sw_of(o)->selected = 0;
      return 0;
    }
    case SWING_JMenu_remove:
    case SWING_JMenu_remove_2: {
      awt_comp *c = comp_of(o);
      if (!c->components) return 0;
      int32_t idx = -1;
      if (op == SWING_JMenu_remove) idx = (int32_t)a0;
      else for (int32_t i = 0; i < jc_list_size(c->components); i++) if (jc_list_get(c->components, i) == a0) { idx = i; break; }
      if (idx >= 0 && idx < jc_list_size(c->components)) jc_list_remove_at(c->components, idx);
      return 0;
    }
    case SWING_JMenu_isPopupMenuVisible: return sw_of(o)->armed;
    case SWING_JMenu_setPopupMenuVisible: sw_of(o)->armed = a0 ? 1 : 0; return 0;
    case SWING_JMenu_getPopupMenu: return sw_of(o)->popupMenu;
    case SWING_JMenu_setMenuLocation: return 0;
    case SWING_JMenu_setDelay: sw_of(o)->maxRowCount = (int32_t)a0; return 0;
    case SWING_JMenu_getDelay: return sw_of(o)->maxRowCount;
    case SWING_JMenu_setArmed: sw_of(o)->armed = a0 ? 1 : 0; return 0;
    case SWING_JMenu_isArmed: return sw_of(o)->armed;

    /* ---------------- JLabel */
    case SWING_JLabel_init:
    case SWING_JLabel_init_2:
    case SWING_JLabel_init_3:
    case SWING_JLabel_init_4:
    case SWING_JLabel_init_5:
    case SWING_JLabel_init_6: {
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 0;
      swing_extra *s = sw_of(o);
      awt_comp *c = comp_of(o);
      if (op == SWING_JLabel_init_2 || op == SWING_JLabel_init_3) c->text = a0;
      if (op == SWING_JLabel_init_3) s->horizontalAlignment = (int32_t)a1;
      if (op == SWING_JLabel_init_4) s->icon = a0;
      if (op == SWING_JLabel_init_5) { s->icon = a0; s->horizontalAlignment = (int32_t)a1; }
      if (op == SWING_JLabel_init_6) { c->text = a0; s->icon = a1; s->horizontalAlignment = (int32_t)a2; }
      return 0;
    }
    case SWING_JLabel_getText: return comp_of(o)->text ? comp_of(o)->text : S("");
    case SWING_JLabel_setText: comp_of(o)->text = a0; return 0;
    case SWING_JLabel_getIcon: return sw_of(o)->icon;
    case SWING_JLabel_setIcon: sw_of(o)->icon = a0; return 0;
    case SWING_JLabel_getHorizontalAlignment: return sw_of(o)->horizontalAlignment;
    case SWING_JLabel_setHorizontalAlignment: sw_of(o)->horizontalAlignment = (int32_t)a0; return 0;
    case SWING_JLabel_getVerticalAlignment: return sw_of(o)->verticalAlignment;
    case SWING_JLabel_setVerticalAlignment: sw_of(o)->verticalAlignment = (int32_t)a0; return 0;
    case SWING_JLabel_getHorizontalTextPosition: return sw_of(o)->htextPos;
    case SWING_JLabel_setHorizontalTextPosition: sw_of(o)->htextPos = (int32_t)a0; return 0;
    case SWING_JLabel_getVerticalTextPosition: return sw_of(o)->vtextPos;
    case SWING_JLabel_setVerticalTextPosition: sw_of(o)->vtextPos = (int32_t)a0; return 0;
    case SWING_JLabel_getDisplayedMnemonic: return sw_of(o)->displayedMnemonic;
    case SWING_JLabel_setDisplayedMnemonic: sw_of(o)->displayedMnemonic = (int32_t)a0; return 0;
    case SWING_JLabel_setLabelFor: sw_of(o)->labelFor = a0; return 0;
    case SWING_JLabel_getLabelFor: return sw_of(o)->labelFor;

    /* ---------------- text components */
    case SWING_JTextComponent_setText:
      comp_of(o)->text = a0 ? a0 : S("");
      comp_of(o)->selStart = comp_of(o)->selEnd = a0 ? ((jc_string *)(intptr_t)a0)->length : 0;
      return 0;
    case SWING_JTextComponent_getText:
      return comp_of(o)->text ? comp_of(o)->text : S("");
    case SWING_JTextComponent_getText_2: {
      int64_t txt = comp_of(o)->text ? comp_of(o)->text : S("");
      int32_t start = (int32_t)a0, end = (int32_t)a1;
      jc_string *st = (jc_string *)(intptr_t)txt;
      if (start < 0) start = 0; if (end > st->length) end = st->length;
      if (end < start) end = start;
      return jc_str_substring(txt, start, end);
    }
    case SWING_JTextComponent_setEditable: comp_of(o)->editable = a0 ? 1 : 0; return 0;
    case SWING_JTextComponent_isEditable: return comp_of(o)->editable;
    case SWING_JTextComponent_setEnabled: comp_of(o)->enabled = a0 ? 1 : 0; return 0;
    case SWING_JTextComponent_isEnabled: return comp_of(o)->enabled;
    case SWING_JTextComponent_getCaretPosition: return comp_of(o)->selEnd;
    case SWING_JTextComponent_setCaretPosition: {
      int32_t p = (int32_t)a0;
      int64_t txt = comp_of(o)->text ? comp_of(o)->text : S("");
      int32_t n = ((jc_string *)(intptr_t)txt)->length;
      if (p < 0) p = 0; if (p > n) p = n;
      comp_of(o)->selStart = comp_of(o)->selEnd = p;
      return 0;
    }
    case SWING_JTextComponent_getSelectionStart: return comp_of(o)->selStart;
    case SWING_JTextComponent_getSelectionEnd: return comp_of(o)->selEnd;
    case SWING_JTextComponent_getSelectedText: {
      awt_comp *c = comp_of(o);
      int64_t txt = c->text ? c->text : S("");
      int32_t n = ((jc_string *)(intptr_t)txt)->length;
      int32_t s1 = c->selStart, s2 = c->selEnd;
      if (s1 < 0) s1 = 0; if (s2 > n) s2 = n; if (s2 < s1) { int32_t t = s1; s1 = s2; s2 = t; }
      if (s1 == s2) return S("");
      return jc_str_substring(txt, s1, s2);
    }
    case SWING_JTextComponent_select: {
      awt_comp *c = comp_of(o);
      int64_t txt = c->text ? c->text : S("");
      int32_t n = ((jc_string *)(intptr_t)txt)->length;
      int32_t s1 = (int32_t)a0, s2 = (int32_t)a1;
      if (s1 < 0) s1 = 0; if (s2 < 0) s2 = 0;
      if (s1 > n) s1 = n; if (s2 > n) s2 = n;
      c->selStart = s1; c->selEnd = s2;
      return 0;
    }
    case SWING_JTextComponent_selectAll: {
      awt_comp *c = comp_of(o);
      int64_t txt = c->text ? c->text : S("");
      c->selStart = 0; c->selEnd = ((jc_string *)(intptr_t)txt)->length;
      return 0;
    }
    case SWING_JTextComponent_getDocument: {
      swing_extra *s = sw_of(o);
      if (!s->document) s->document = new_obj("javax/swing/text/Document");
      return s->document;
    }
    case SWING_JTextComponent_setDocument: sw_of(o)->document = a0; return 0;
    case SWING_JTextComponent_copy:
    case SWING_JTextComponent_cut:
    case SWING_JTextComponent_paste: return 0;
    case SWING_JTextComponent_replaceSelection: {
      awt_comp *c = comp_of(o);
      int64_t txt = c->text ? c->text : S("");
      int32_t n = ((jc_string *)(intptr_t)txt)->length;
      int32_t s1 = c->selStart, s2 = c->selEnd;
      if (s1 > s2) { int32_t t = s1; s1 = s2; s2 = t; }
      if (s1 < 0) s1 = 0; if (s2 > n) s2 = n;
      int64_t sb = jc_sb_new();
      if (s1 > 0) jc_sb_append_str(sb, jc_str_substring(txt, 0, s1));
      if (a0) jc_sb_append_str(sb, a0);
      if (s2 < n) jc_sb_append_str(sb, jc_str_substring(txt, s2, n));
      c->text = jc_sb_to_string(sb);
      c->selStart = c->selEnd = s1 + (a0 ? ((jc_string *)(intptr_t)a0)->length : 0);
      return 0;
    }

    /* ---------------- JTextField / JPasswordField */
    case SWING_JTextField_init:
    case SWING_JTextField_init_2:
    case SWING_JTextField_init_3:
    case SWING_JTextField_init_4:
    case SWING_JPasswordField_init:
    case SWING_JPasswordField_init_2:
    case SWING_JPasswordField_init_3:
    case SWING_JPasswordField_init_4: {
      sw_init_jc(o, 0, 1);
      awt_comp *c = comp_of(o);
      c->opaque = 1;
      c->editable = 1;
      c->text = S("");
      if (c->bg) *(int32_t *)((char *)(intptr_t)c->bg + 8) = 0xffffffff;
      int is_pw = sw_class_is(o, "javax/swing/JPasswordField");
      if (is_pw) { c->echoSet = 1; c->echoChar = '*'; }
      if (op == SWING_JTextField_init_2 || op == SWING_JPasswordField_init_2) c->text = a0;
      if (op == SWING_JTextField_init_3 || op == SWING_JPasswordField_init_3) c->columns = (int32_t)a0;
      if (op == SWING_JTextField_init_4 || op == SWING_JPasswordField_init_4) {
        c->text = a0; c->columns = (int32_t)a1;
      }
      c->selStart = c->selEnd = 0;
      return 0;
    }
    case SWING_JTextField_getColumns:
    case SWING_JTextArea_getColumns: return comp_of(o)->columns;
    case SWING_JTextField_setColumns:
    case SWING_JTextArea_setColumns: comp_of(o)->columns = (int32_t)a0; return 0;
    case SWING_JTextField_getEchoChar: return comp_of(o)->echoChar;
    case SWING_JTextField_setEchoChar: comp_of(o)->echoChar = (int32_t)a0; comp_of(o)->echoSet = 1; return 0;
    case SWING_JTextField_echoCharIsSet: return comp_of(o)->echoSet;
    case SWING_JTextField_addActionListener: comp_add_listener(o, "java/awt/event/ActionListener", a0); return 0;
    case SWING_JTextField_removeActionListener: comp_remove_listener(o, "java/awt/event/ActionListener", a0); return 0;
    case SWING_JTextField_getActionListeners:
      return comp_get_listeners(o, "java/awt/event/ActionListener", "[Ljava/awt/event/ActionListener;");
    case SWING_JTextField_postActionEvent:
      sw_fire_action(o, 0); return 0;
    case SWING_JTextField_setActionCommand: comp_of(o)->actionCommand = a0; return 0;
    case SWING_JTextField_getActionCommand: {
      awt_comp *c = comp_of(o);
      return c->actionCommand ? c->actionCommand : (c->text ? c->text : S(""));
    }
    case SWING_JPasswordField_getPassword: {
      int64_t txt = comp_of(o)->text ? comp_of(o)->text : S("");
      return jc_str_toCharArray(txt);
    }
    case SWING_JPasswordField_getText: return comp_of(o)->text ? comp_of(o)->text : S("");

    /* ---------------- JTextArea */
    case SWING_JTextArea_init:
    case SWING_JTextArea_init_2:
    case SWING_JTextArea_init_3:
    case SWING_JTextArea_init_4: {
      sw_init_jc(o, 0, 1);
      awt_comp *c = comp_of(o);
      c->opaque = 1;
      c->editable = 1;
      c->text = S("");
      if (c->bg) *(int32_t *)((char *)(intptr_t)c->bg + 8) = 0xffffffff;
      if (op == SWING_JTextArea_init_2) c->text = a0;
      if (op == SWING_JTextArea_init_3) { c->rows = (int32_t)a0; c->columns = (int32_t)a1; }
      if (op == SWING_JTextArea_init_4) { c->text = a0; c->rows = (int32_t)a1; c->columns = (int32_t)a2; }
      c->selStart = c->selEnd = 0;
      return 0;
    }
    case SWING_JTextArea_append: {
      awt_comp *c = comp_of(o);
      int64_t sb = jc_sb_new();
      if (c->text) jc_sb_append_str(sb, c->text);
      if (a0) jc_sb_append_str(sb, a0);
      c->text = jc_sb_to_string(sb);
      c->selStart = c->selEnd = ((jc_string *)(intptr_t)c->text)->length;
      return 0;
    }
    case SWING_JTextArea_insert: {
      awt_comp *c = comp_of(o);
      int64_t txt = c->text ? c->text : S("");
      jc_string *st = (jc_string *)(intptr_t)txt;
      int32_t pos = (int32_t)a1;
      if (pos < 0) pos = 0; if (pos > st->length) pos = st->length;
      int64_t sb = jc_sb_new();
      if (pos > 0) jc_sb_append_str(sb, jc_str_substring(txt, 0, pos));
      if (a0) jc_sb_append_str(sb, a0);
      if (pos < st->length) jc_sb_append_str(sb, jc_str_substring(txt, pos, st->length));
      c->text = jc_sb_to_string(sb);
      return 0;
    }
    case SWING_JTextArea_replaceRange: {
      awt_comp *c = comp_of(o);
      int64_t txt = c->text ? c->text : S("");
      jc_string *st = (jc_string *)(intptr_t)txt;
      int32_t s1 = (int32_t)a1, s2 = (int32_t)a2;
      if (s1 < 0) s1 = 0; if (s2 < s1) s2 = s1; if (s2 > st->length) s2 = st->length; if (s1 > st->length) s1 = st->length;
      int64_t sb = jc_sb_new();
      if (s1 > 0) jc_sb_append_str(sb, jc_str_substring(txt, 0, s1));
      if (a0) jc_sb_append_str(sb, a0);
      if (s2 < st->length) jc_sb_append_str(sb, jc_str_substring(txt, s2, st->length));
      c->text = jc_sb_to_string(sb);
      return 0;
    }
    case SWING_JTextArea_getRows: return comp_of(o)->rows;
    case SWING_JTextArea_setRows: comp_of(o)->rows = (int32_t)a0; return 0;
    case SWING_JTextArea_getLineCount: {
      int64_t txt = comp_of(o)->text ? comp_of(o)->text : S("");
      jc_string *st = (jc_string *)(intptr_t)txt;
      int32_t lines = 1;
      for (int32_t i = 0; i < st->length; i++) if (st->chars[i] == '\n') lines++;
      return lines;
    }
    case SWING_JTextArea_setLineWrap: sw_of(o)->lineWrap = a0 ? 1 : 0; return 0;
    case SWING_JTextArea_getLineWrap: return sw_of(o)->lineWrap;
    case SWING_JTextArea_setWrapStyleWord: sw_of(o)->wrapStyleWord = a0 ? 1 : 0; return 0;
    case SWING_JTextArea_getWrapStyleWord: return sw_of(o)->wrapStyleWord;
    case SWING_JTextArea_getLineStartOffset:
    case SWING_JTextArea_getLineEndOffset:
    case SWING_JTextArea_getLineOfOffset: {
      int64_t txt = comp_of(o)->text ? comp_of(o)->text : S("");
      jc_string *st = (jc_string *)(intptr_t)txt;
      int32_t want = (int32_t)a0;
      if (op == SWING_JTextArea_getLineOfOffset) {
        int32_t line = 0, pos = want < 0 ? 0 : want;
        if (pos > st->length) pos = st->length;
        for (int32_t i = 0; i < pos; i++) if (st->chars[i] == '\n') line++;
        return line;
      }
      int32_t line = 0, start = 0;
      for (int32_t i = 0; i <= st->length; i++) {
        if (i == st->length || st->chars[i] == '\n') {
          if (line == want) {
            if (op == SWING_JTextArea_getLineStartOffset) return start;
            return i < st->length ? i + 1 : i;
          }
          line++; start = i + 1;
        }
      }
      return st->length;
    }

    /* ---------------- JComboBox */
    case SWING_JComboBox_init:
    case SWING_JComboBox_init_2:
    case SWING_JComboBox_init_3:
    case SWING_JComboBox_init_4: {
      sw_init_jc(o, 0, 1);
      awt_comp *c = comp_of(o);
      c->opaque = 1; c->selectedIndex = -1; c->selected = 0; c->editable = 0;
      sw_of(o)->maxRowCount = 8;
      if (c->bg) *(int32_t *)((char *)(intptr_t)c->bg + 8) = 0xffffffff;
      if (op == SWING_JComboBox_init_2 && a0) {
        int32_t n = arr_len(a0);
        for (int32_t i = 0; i < n; i++) {
          int64_t v = arr_get(a0, i);
          if (!c->items) c->items = new_list();
          jc_list_add(c->items, v);
        }
      } else if (op == SWING_JComboBox_init_4 && a0) {
        sw_of(o)->listModel = a0;
      } else if (op == SWING_JComboBox_init_3 && a0) {
        int64_t n = call_cb(a0, "java/util/List", "size", "()I", NULL, 0, NULL);
        for (int32_t i = 0; i < n; i++) {
          int64_t av[1] = {i};
          int64_t v = call_cb(a0, "java/util/List", "get", "(I)Ljava/lang/Object;", av, 1, NULL);
          if (!c->items) c->items = new_list();
          jc_list_add(c->items, v);
        }
      }
      int32_t n = sw_combo_count(o);
      if (n > 0) { c->selectedIndex = 0; c->selected = sw_combo_at(o, 0); }
      return 0;
    }
    case SWING_JComboBox_addItem: {
      int64_t l = sw_combo_list(o);
      jc_list_add(l, a0);
      awt_comp *c = comp_of(o);
      if (c->selectedIndex < 0) { c->selectedIndex = 0; c->selected = a0; }
      return 0;
    }
    case SWING_JComboBox_insertItemAt: {
      int64_t l = sw_combo_list(o);
      int32_t idx = (int32_t)a1;
      if (idx < 0 || idx > jc_list_size(l)) idx = jc_list_size(l);
      jc_list_add_at(l, idx, a0);
      return 0;
    }
    case SWING_JComboBox_removeItem: {
      int64_t l = sw_combo_list(o);
      for (int32_t i = 0; i < jc_list_size(l); i++)
        if (jc_obj_equals(jc_list_get(l, i), a0)) { jc_list_remove_at(l, i); break; }
      return 0;
    }
    case SWING_JComboBox_removeItemAt: {
      int64_t l = sw_combo_list(o);
      int32_t idx = (int32_t)a0;
      if (idx >= 0 && idx < jc_list_size(l)) jc_list_remove_at(l, idx);
      return 0;
    }
    case SWING_JComboBox_removeAllItems:
      jc_list_clear(sw_combo_list(o));
      comp_of(o)->selectedIndex = -1; comp_of(o)->selected = 0;
      return 0;
    case SWING_JComboBox_getItemCount: return sw_combo_count(o);
    case SWING_JComboBox_getItemAt: return sw_combo_at(o, (int32_t)a0);
    case SWING_JComboBox_getSelectedItem: {
      awt_comp *c = comp_of(o);
      if (c->selected) return c->selected;
      if (c->selectedIndex >= 0) return sw_combo_at(o, c->selectedIndex);
      return 0;
    }
    case SWING_JComboBox_setSelectedIndex: {
      awt_comp *c = comp_of(o);
      int32_t n = sw_combo_count(o), idx = (int32_t)a0;
      if (idx < 0 || idx >= n) { if (idx != -1) return 0; }
      c->selectedIndex = idx;
      c->selected = idx >= 0 ? sw_combo_at(o, idx) : 0;
      sw_fire_item(o, idx >= 0 ? 1 : 0);
      sw_fire_action(o, 0);
      return 0;
    }
    case SWING_JComboBox_setSelectedItem: {
      awt_comp *c = comp_of(o);
      int32_t n = sw_combo_count(o);
      c->selected = a0;
      c->selectedIndex = -1;
      for (int32_t i = 0; i < n; i++)
        if (jc_obj_equals(sw_combo_at(o, i), a0)) { c->selectedIndex = i; break; }
      sw_fire_item(o, 1);
      sw_fire_action(o, 0);
      return 0;
    }
    case SWING_JComboBox_getSelectedIndex: return comp_of(o)->selectedIndex;
    case SWING_JComboBox_addActionListener: comp_add_listener(o, "java/awt/event/ActionListener", a0); return 0;
    case SWING_JComboBox_removeActionListener: comp_remove_listener(o, "java/awt/event/ActionListener", a0); return 0;
    case SWING_JComboBox_getActionListeners:
      return comp_get_listeners(o, "java/awt/event/ActionListener", "[Ljava/awt/event/ActionListener;");
    case SWING_JComboBox_addItemListener: comp_add_listener(o, "java/awt/event/ItemListener", a0); return 0;
    case SWING_JComboBox_removeItemListener: comp_remove_listener(o, "java/awt/event/ItemListener", a0); return 0;
    case SWING_JComboBox_setEditable: comp_of(o)->editable = a0 ? 1 : 0; return 0;
    case SWING_JComboBox_isEditable: return comp_of(o)->editable;
    case SWING_JComboBox_setMaximumRowCount: sw_of(o)->maxRowCount = (int32_t)a0; return 0;
    case SWING_JComboBox_getMaximumRowCount: return sw_of(o)->maxRowCount;
    case SWING_JComboBox_getModel: {
      swing_extra *s = sw_of(o);
      if (!s->listModel) {
        int64_t m = new_obj("javax/swing/DefaultComboBoxModel");
        sw_default_list_init(m);
        sw_list_model *lm = sw_list_model_of(m);
        awt_comp *c = comp_of(o);
        if (c->items) for (int32_t i = 0; i < jc_list_size(c->items); i++) jc_list_add(lm->items, jc_list_get(c->items, i));
        lm->selectedIndex = c->selectedIndex;
        lm->selectedItem = c->selected;
        s->listModel = m;
      }
      return s->listModel;
    }
    case SWING_JComboBox_setModel:
      sw_of(o)->listModel = a0;
      if (a0) {
        comp_of(o)->selectedIndex = 0;
        comp_of(o)->selected = sw_combo_at(o, 0);
      }
      return 0;
    case SWING_JComboBox_getActionCommand: {
      awt_comp *c = comp_of(o);
      return c->actionCommand ? c->actionCommand : (c->selected ? sw_obj_str(c->selected) : S(""));
    }
    case SWING_JComboBox_setActionCommand: comp_of(o)->actionCommand = a0; return 0;

    /* ---------------- JList */
    case SWING_JList_init:
    case SWING_JList_init_2:
    case SWING_JList_init_3:
    case SWING_JList_init_4: {
      sw_init_jc(o, 0, 1);
      awt_comp *c = comp_of(o);
      c->opaque = 1; c->selectedIndex = -1; c->selected = 0;
      if (c->bg) *(int32_t *)((char *)(intptr_t)c->bg + 8) = 0xffffffff;
      sw_of(o)->selectionMode = 2;
      sw_of(o)->visibleRows = 8;
      if (op == SWING_JList_init_2 && a0) {
        int32_t n = arr_len(a0);
        c->items = new_list();
        for (int32_t i = 0; i < n; i++) jc_list_add(c->items, arr_get(a0, i));
      } else if (op == SWING_JList_init_3 && a0) {
        sw_of(o)->listModel = a0;
      }
      return 0;
    }
    case SWING_JList_setListData:
    case SWING_JList_setListData_2: {
      awt_comp *c = comp_of(o);
      if (!c->items) c->items = new_list();
      jc_list_clear(c->items);
      sw_of(o)->listModel = 0;
      if (a0) {
        int32_t n = arr_len(a0);
        for (int32_t i = 0; i < n; i++) jc_list_add(c->items, arr_get(a0, i));
      }
      sw_list_clear_selection(o);
      return 0;
    }
    case SWING_JList_setModel: sw_of(o)->listModel = a0; sw_list_clear_selection(o); return 0;
    case SWING_JList_getModel: {
      swing_extra *s = sw_of(o);
      if (!s->listModel) {
        int64_t m = new_obj("javax/swing/DefaultListModel");
        sw_default_list_init(m);
        sw_list_model *lm = sw_list_model_of(m);
        awt_comp *c = comp_of(o);
        if (c->items) for (int32_t i = 0; i < jc_list_size(c->items); i++) jc_list_add(lm->items, jc_list_get(c->items, i));
        s->listModel = m;
      }
      return s->listModel;
    }
    case SWING_JList_getSelectedIndex: return comp_of(o)->selectedIndex;
    case SWING_JList_setSelectedIndex: {
      sw_list_clear_selection(o);
      int32_t idx = (int32_t)a0;
      int32_t n = sw_list_count(o);
      if (idx >= 0 && idx < n) {
        comp_of(o)->selectedIndex = idx;
        comp_of(o)->selected = sw_list_at(o, idx);
      }
      sw_fire_selection(o, idx, idx, 0);
      return 0;
    }
    case SWING_JList_getSelectedIndices: {
      swing_extra *s = sw_of(o);
      int32_t vals[128]; int32_t n = 0;
      if (s->selectedIndices) {
        for (int32_t i = 0; i < jc_list_size(s->selectedIndices); i++) {
          if (n < 128) vals[n++] = (int32_t)*(int64_t *)((char *)(intptr_t)jc_list_get(s->selectedIndices, i) + 8);
        }
      } else if (comp_of(o)->selectedIndex >= 0) {
        vals[n++] = comp_of(o)->selectedIndex;
      }
      return sw_list_new_array(vals, n);
    }
    case SWING_JList_setSelectedIndices: {
      swing_extra *s = sw_of(o);
      if (!s->selectedIndices) s->selectedIndices = new_list();
      jc_list_clear(s->selectedIndices);
      int32_t n = a0 ? arr_len(a0) : 0;
      int32_t first = -1, last = -1;
      for (int32_t i = 0; i < n; i++) {
        int32_t idx = arr_i(a0, i);
        jc_list_add(s->selectedIndices, boxi(idx));
        if (first < 0 || idx < first) first = idx;
        if (idx > last) last = idx;
      }
      comp_of(o)->selectedIndex = first;
      comp_of(o)->selected = first >= 0 ? sw_list_at(o, first) : 0;
      sw_fire_selection(o, first, last, 0);
      return 0;
    }
    case SWING_JList_getSelectedValue: {
      awt_comp *c = comp_of(o);
      if (c->selected) return c->selected;
      if (c->selectedIndex >= 0) return sw_list_at(o, c->selectedIndex);
      return 0;
    }
    case SWING_JList_setSelectedValue: {
      int32_t n = sw_list_count(o), idx = -1;
      for (int32_t i = 0; i < n; i++) if (jc_obj_equals(sw_list_at(o, i), a0)) { idx = i; break; }
      sw_list_clear_selection(o);
      comp_of(o)->selectedIndex = idx;
      comp_of(o)->selected = a0;
      sw_fire_selection(o, idx, idx, 0);
      return 0;
    }
    case SWING_JList_isSelectedIndex: return sw_list_is_selected(o, (int32_t)a0);
    case SWING_JList_getSelectionMode: return sw_of(o)->selectionMode;
    case SWING_JList_setSelectionMode: sw_of(o)->selectionMode = (int32_t)a0; return 0;
    case SWING_JList_getVisibleRowCount: return sw_of(o)->visibleRows;
    case SWING_JList_setVisibleRowCount: sw_of(o)->visibleRows = (int32_t)a0; return 0;
    case SWING_JList_addListSelectionListener: comp_add_listener(o, "javax/swing/event/ListSelectionListener", a0); return 0;
    case SWING_JList_removeListSelectionListener: comp_remove_listener(o, "javax/swing/event/ListSelectionListener", a0); return 0;
    case SWING_JList_getListSelectionListeners:
      return comp_get_listeners(o, "javax/swing/event/ListSelectionListener", "[Ljavax/swing/event/ListSelectionListener;");
    case SWING_JList_ensureIndexIsVisible: return 0;
    case SWING_JList_clearSelection: sw_list_clear_selection(o); return 0;
    case SWING_JList_setFixedCellHeight: sw_of(o)->fixedCellHeight = (int32_t)a0; return 0;
    case SWING_JList_setFixedCellWidth: sw_of(o)->fixedCellWidth = (int32_t)a0; return 0;

    /* ---------------- DefaultListModel / DefaultComboBoxModel */
    case SWING_DefaultListModel_init:
      sw_default_list_init(o); return 0;
    case SWING_DefaultListModel_addElement:
    case SWING_DefaultComboBoxModel_addElement: {
      sw_list_model *m = sw_list_model_of(o);
      jc_list_add(m->items, a0);
      if (sw_class_is(o, "javax/swing/DefaultComboBoxModel") && m->selectedIndex < 0) {
        m->selectedIndex = 0; m->selectedItem = a0;
      }
      return 0;
    }
    case SWING_DefaultListModel_insertElementAt:
    case SWING_DefaultComboBoxModel_insertElementAt: {
      sw_list_model *m = sw_list_model_of(o);
      int32_t idx = (int32_t)a1;
      if (idx < 0 || idx > jc_list_size(m->items)) idx = jc_list_size(m->items);
      jc_list_add_at(m->items, idx, a0);
      return 0;
    }
    case SWING_DefaultListModel_removeElement: {
      sw_list_model *m = sw_list_model_of(o);
      for (int32_t i = 0; i < jc_list_size(m->items); i++)
        if (jc_obj_equals(jc_list_get(m->items, i), a0)) { jc_list_remove_at(m->items, i); return 1; }
      return 0;
    }
    case SWING_DefaultListModel_removeElementAt:
    case SWING_DefaultComboBoxModel_removeElementAt: {
      sw_list_model *m = sw_list_model_of(o);
      int32_t idx = (int32_t)a0;
      if (idx >= 0 && idx < jc_list_size(m->items)) jc_list_remove_at(m->items, idx);
      if (m->selectedIndex >= jc_list_size(m->items)) m->selectedIndex = jc_list_size(m->items) - 1;
      return 0;
    }
    case SWING_DefaultListModel_removeAllElements:
    case SWING_DefaultListModel_clear:
    case SWING_DefaultComboBoxModel_removeAllElements: {
      sw_list_model *m = sw_list_model_of(o);
      jc_list_clear(m->items);
      m->selectedIndex = -1; m->selectedItem = 0;
      return 0;
    }
    case SWING_DefaultListModel_getSize:
    case SWING_DefaultListModel_size:
    case SWING_DefaultComboBoxModel_getSize:
      return jc_list_size(sw_list_model_of(o)->items);
    case SWING_DefaultListModel_getElementAt:
    case SWING_DefaultComboBoxModel_getElementAt: {
      sw_list_model *m = sw_list_model_of(o);
      int32_t idx = (int32_t)a0;
      if (idx < 0 || idx >= jc_list_size(m->items)) return 0;
      return jc_list_get(m->items, idx);
    }
    case SWING_DefaultListModel_setElementAt: {
      sw_list_model *m = sw_list_model_of(o);
      int32_t idx = (int32_t)a1;
      if (idx >= 0 && idx < jc_list_size(m->items)) jc_list_set(m->items, idx, a0);
      return 0;
    }
    case SWING_DefaultListModel_indexOf:
    case SWING_DefaultComboBoxModel_getIndexOf: {
      sw_list_model *m = sw_list_model_of(o);
      for (int32_t i = 0; i < jc_list_size(m->items); i++)
        if (jc_obj_equals(jc_list_get(m->items, i), a0)) return i;
      return -1;
    }
    case SWING_DefaultListModel_contains: {
      sw_list_model *m = sw_list_model_of(o);
      for (int32_t i = 0; i < jc_list_size(m->items); i++)
        if (jc_obj_equals(jc_list_get(m->items, i), a0)) return 1;
      return 0;
    }
    case SWING_DefaultListModel_isEmpty: return jc_list_size(sw_list_model_of(o)->items) == 0;
    case SWING_DefaultListModel_toArray: {
      int64_t l = sw_list_model_of(o)->items;
      int32_t n = jc_list_size(l);
      int64_t arr = new_array_ref("[Ljava/lang/Object;", n);
      for (int32_t i = 0; i < n; i++) arr_set(arr, i, jc_list_get(l, i));
      return arr;
    }
    case SWING_DefaultListModel_firstElement:
    case SWING_DefaultListModel_lastElement: {
      int64_t l = sw_list_model_of(o)->items;
      int32_t n = jc_list_size(l);
      if (n == 0) return 0;
      return jc_list_get(l, op == SWING_DefaultListModel_firstElement ? 0 : n - 1);
    }
    case SWING_DefaultListModel_add: {
      sw_list_model *m = sw_list_model_of(o);
      int32_t idx = (int32_t)a0;
      if (idx < 0 || idx > jc_list_size(m->items)) idx = jc_list_size(m->items);
      jc_list_add_at(m->items, idx, a1);
      return 0;
    }
    case SWING_DefaultListModel_remove: {
      sw_list_model *m = sw_list_model_of(o);
      int32_t idx = (int32_t)a0;
      if (idx < 0 || idx >= jc_list_size(m->items)) return 0;
      return jc_list_remove_at(m->items, idx);
    }
    case SWING_DefaultListModel_addListDataListener:
    case SWING_DefaultListModel_removeListDataListener: return 0;
    case SWING_DefaultComboBoxModel_init:
      sw_default_list_init(o); return 0;
    case SWING_DefaultComboBoxModel_init_2: {
      sw_default_list_init(o);
      sw_list_model *m = sw_list_model_of(o);
      if (a0) {
        int32_t n = arr_len(a0);
        for (int32_t i = 0; i < n; i++) jc_list_add(m->items, arr_get(a0, i));
      }
      if (jc_list_size(m->items) > 0) { m->selectedIndex = 0; m->selectedItem = jc_list_get(m->items, 0); }
      return 0;
    }
    case SWING_DefaultComboBoxModel_getSelectedItem: {
      sw_list_model *m = sw_list_model_of(o);
      if (m->selectedItem) return m->selectedItem;
      if (m->selectedIndex >= 0 && m->selectedIndex < jc_list_size(m->items))
        return jc_list_get(m->items, m->selectedIndex);
      return 0;
    }
    case SWING_DefaultComboBoxModel_setSelectedItem: {
      sw_list_model *m = sw_list_model_of(o);
      m->selectedItem = a0;
      m->selectedIndex = -1;
      for (int32_t i = 0; i < jc_list_size(m->items); i++)
        if (jc_obj_equals(jc_list_get(m->items, i), a0)) { m->selectedIndex = i; break; }
      return 0;
    }
    case SWING_DefaultComboBoxModel_removeElement: {
      sw_list_model *m = sw_list_model_of(o);
      for (int32_t i = 0; i < jc_list_size(m->items); i++)
        if (jc_obj_equals(jc_list_get(m->items, i), a0)) { jc_list_remove_at(m->items, i); break; }
      return 0;
    }

    /* ---------------- JScrollPane */
    case SWING_JScrollPane_init:
    case SWING_JScrollPane_init_2:
    case SWING_JScrollPane_init_3:
    case SWING_JScrollPane_init_4: {
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 1;
      swing_extra *s = sw_of(o);
      s->hPolicy = 20; s->vPolicy = 20; s->wheelScrolling = 1;
      if (op == SWING_JScrollPane_init_2 && a0) {
        int64_t vp = sw_scroll_viewport(o);
        sw_of(vp)->view = a0; comp_of(a0)->parent = vp;
      } else if (op == SWING_JScrollPane_init_3 && a0) {
        s->vPolicy = (int32_t)a1; s->hPolicy = (int32_t)a2;
        int64_t vp = sw_scroll_viewport(o);
        sw_of(vp)->view = a0; comp_of(a0)->parent = vp;
      } else if (op == SWING_JScrollPane_init_4 && a0) {
        s->viewport = a0; comp_of(a0)->parent = o;
      }
      return 0;
    }
    case SWING_JScrollPane_setViewportView: {
      int64_t vp = sw_scroll_viewport(o);
      sw_of(vp)->view = a0;
      if (a0) comp_of(a0)->parent = vp;
      sw_layout(o);
      return 0;
    }
    case SWING_JScrollPane_getViewportView: {
      int64_t vp = sw_scroll_viewport(o);
      return sw_of(vp)->view;
    }
    case SWING_JScrollPane_getViewport: return sw_scroll_viewport(o);
    case SWING_JScrollPane_setViewport:
      sw_of(o)->viewport = a0;
      if (a0) comp_of(a0)->parent = o;
      return 0;
    case SWING_JScrollPane_getHorizontalScrollBar: {
      swing_extra *s = sw_of(o);
      if (!s->right) {
        s->right = new_obj("javax/swing/JScrollBar");
        sw_init_jc(s->right, 0, 1);
        comp_of(s->right)->orientation = 0;
      }
      return s->right;
    }
    case SWING_JScrollPane_getVerticalScrollBar: {
      swing_extra *s = sw_of(o);
      if (!s->left) {
        s->left = new_obj("javax/swing/JScrollBar");
        sw_init_jc(s->left, 0, 1);
        comp_of(s->left)->orientation = 1;
      }
      return s->left;
    }
    case SWING_JScrollPane_setHorizontalScrollBar: sw_of(o)->right = a0; if (a0) comp_of(a0)->orientation = 0; return 0;
    case SWING_JScrollPane_setVerticalScrollBar: sw_of(o)->left = a0; if (a0) comp_of(a0)->orientation = 1; return 0;
    case SWING_JScrollPane_setHorizontalScrollBarPolicy:
    case SWING_JScrollPane_setVerticalScrollBarPolicy:
      if (op == SWING_JScrollPane_setHorizontalScrollBarPolicy) sw_of(o)->hPolicy = (int32_t)a0;
      else sw_of(o)->vPolicy = (int32_t)a0;
      return 0;
    case SWING_JScrollPane_getHorizontalScrollBarPolicy: return sw_of(o)->hPolicy;
    case SWING_JScrollPane_getVerticalScrollBarPolicy: return sw_of(o)->vPolicy;
    case SWING_JScrollPane_setViewportBorder: sw_of(o)->viewportBorder = a0; return 0;
    case SWING_JScrollPane_getViewportBorder: return sw_of(o)->viewportBorder;
    case SWING_JScrollPane_setWheelScrollingEnabled: sw_of(o)->wheelScrolling = a0 ? 1 : 0; return 0;
    case SWING_JScrollPane_isWheelScrollingEnabled: return sw_of(o)->wheelScrolling;
    case SWING_JScrollPane_setColumnHeaderView:
    case SWING_JScrollPane_setRowHeaderView: return 0;
    case SWING_JScrollPane_doLayout: sw_layout(o); return 0;

    /* ---------------- JScrollBar */
    case SWING_JScrollBar_init:
    case SWING_JScrollBar_init_2:
    case SWING_JScrollBar_init_3: {
      sw_init_jc(o, 0, 1);
      awt_comp *c = comp_of(o);
      c->opaque = 1;
      c->orientation = op == SWING_JScrollBar_init_2 ? (int32_t)a0 : 1;
      c->scrollMin = 0; c->scrollMax = 100; c->scrollVisible = 10; c->scrollValue = 0;
      c->unitInc = 10; c->blockInc = 10;
      if (op == SWING_JScrollBar_init_3) {
        c->orientation = (int32_t)a0;
        c->scrollValue = (int32_t)a1; c->scrollVisible = (int32_t)a2;
        c->scrollMin = (int32_t)a3; c->scrollMax = (int32_t)a4;
      }
      return 0;
    }
    case SWING_JScrollBar_setValues: {
      awt_comp *c = comp_of(o);
      c->scrollValue = (int32_t)a0; c->scrollVisible = (int32_t)a1;
      c->scrollMin = (int32_t)a2; c->scrollMax = (int32_t)a3;
      sw_fire_adjust(o, 5);
      return 0;
    }
    case SWING_JScrollBar_getValue: return comp_of(o)->scrollValue;
    case SWING_JScrollBar_setValue: comp_of(o)->scrollValue = (int32_t)a0; sw_fire_adjust(o, 5); return 0;
    case SWING_JScrollBar_getMinimum: return comp_of(o)->scrollMin;
    case SWING_JScrollBar_setMinimum: comp_of(o)->scrollMin = (int32_t)a0; return 0;
    case SWING_JScrollBar_getMaximum: return comp_of(o)->scrollMax;
    case SWING_JScrollBar_setMaximum: comp_of(o)->scrollMax = (int32_t)a0; return 0;
    case SWING_JScrollBar_getVisibleAmount: return comp_of(o)->scrollVisible;
    case SWING_JScrollBar_setVisibleAmount: comp_of(o)->scrollVisible = (int32_t)a0; return 0;
    case SWING_JScrollBar_getUnitIncrement: return comp_of(o)->unitInc;
    case SWING_JScrollBar_setUnitIncrement: comp_of(o)->unitInc = (int32_t)a0; return 0;
    case SWING_JScrollBar_getBlockIncrement: return comp_of(o)->blockInc;
    case SWING_JScrollBar_setBlockIncrement: comp_of(o)->blockInc = (int32_t)a0; return 0;
    case SWING_JScrollBar_getOrientation: return comp_of(o)->orientation;
    case SWING_JScrollBar_setOrientation: comp_of(o)->orientation = (int32_t)a0; return 0;
    case SWING_JScrollBar_addAdjustmentListener: comp_add_listener(o, "java/awt/event/AdjustmentListener", a0); return 0;
    case SWING_JScrollBar_removeAdjustmentListener: comp_remove_listener(o, "java/awt/event/AdjustmentListener", a0); return 0;
    case SWING_JScrollBar_getAdjustmentListeners:
      return comp_get_listeners(o, "java/awt/event/AdjustmentListener", "[Ljava/awt/event/AdjustmentListener;");
    case SWING_JScrollBar_setModel: case SWING_JScrollBar_getModel: return a0;

    /* ---------------- JSlider */
    case SWING_JSlider_init:
    case SWING_JSlider_init_2:
    case SWING_JSlider_init_3:
    case SWING_JSlider_init_4:
    case SWING_JSlider_init_5: {
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 1;
      swing_extra *s = sw_of(o);
      awt_comp *c = comp_of(o);
      s->min = 0; s->max = 100; s->value = 50;
      c->orientation = 0;
      if (op == SWING_JSlider_init_2) c->orientation = (int32_t)a0;
      else if (op == SWING_JSlider_init_3) { s->min = (int32_t)a0; s->max = (int32_t)a1; s->value = (s->min + s->max) / 2; }
      else if (op == SWING_JSlider_init_4) { s->min = (int32_t)a0; s->max = (int32_t)a1; s->value = (int32_t)a2; }
      else if (op == SWING_JSlider_init_5) { s->min = (int32_t)a0; s->max = (int32_t)a1; s->value = (int32_t)a2; c->orientation = (int32_t)a3; }
      return 0;
    }
    case SWING_JSlider_getMinimum: return sw_of(o)->min;
    case SWING_JSlider_setMinimum: sw_of(o)->min = (int32_t)a0; return 0;
    case SWING_JSlider_getMaximum: return sw_of(o)->max;
    case SWING_JSlider_setMaximum: sw_of(o)->max = (int32_t)a0; return 0;
    case SWING_JSlider_getValue: return sw_of(o)->value;
    case SWING_JSlider_setValue: {
      swing_extra *s = sw_of(o);
      int32_t v = (int32_t)a0;
      if (v < s->min) v = s->min; if (v > s->max) v = s->max;
      if (s->value != v) { s->value = v; sw_fire_change(o); }
      return 0;
    }
    case SWING_JSlider_setValues: {
      swing_extra *s = sw_of(o);
      s->min = (int32_t)a0; s->max = (int32_t)a1; s->value = (int32_t)a2;
      sw_fire_change(o);
      return 0;
    }
    case SWING_JSlider_getOrientation: return comp_of(o)->orientation;
    case SWING_JSlider_setOrientation: comp_of(o)->orientation = (int32_t)a0; return 0;
    case SWING_JSlider_getInverted: return sw_of(o)->inverted;
    case SWING_JSlider_setInverted: sw_of(o)->inverted = a0 ? 1 : 0; return 0;
    case SWING_JSlider_getPaintTicks: return sw_of(o)->paintTicks;
    case SWING_JSlider_setPaintTicks: sw_of(o)->paintTicks = a0 ? 1 : 0; return 0;
    case SWING_JSlider_getPaintLabels: return sw_of(o)->paintLabels;
    case SWING_JSlider_setPaintLabels: sw_of(o)->paintLabels = a0 ? 1 : 0; return 0;
    case SWING_JSlider_getPaintTrack: return 1;
    case SWING_JSlider_setPaintTrack: return 0;
    case SWING_JSlider_getMajorTickSpacing: return sw_of(o)->majorTick;
    case SWING_JSlider_setMajorTickSpacing: sw_of(o)->majorTick = (int32_t)a0; return 0;
    case SWING_JSlider_getMinorTickSpacing: return sw_of(o)->minorTick;
    case SWING_JSlider_setMinorTickSpacing: sw_of(o)->minorTick = (int32_t)a0; return 0;
    case SWING_JSlider_getSnapToTicks: return sw_of(o)->snap;
    case SWING_JSlider_setSnapToTicks: sw_of(o)->snap = a0 ? 1 : 0; return 0;
    case SWING_JSlider_addChangeListener: comp_add_listener(o, "javax/swing/event/ChangeListener", a0); return 0;
    case SWING_JSlider_removeChangeListener: comp_remove_listener(o, "javax/swing/event/ChangeListener", a0); return 0;
    case SWING_JSlider_getChangeListeners:
      return comp_get_listeners(o, "javax/swing/event/ChangeListener", "[Ljavax/swing/event/ChangeListener;");

    /* ---------------- JProgressBar */
    case SWING_JProgressBar_init:
    case SWING_JProgressBar_init_2:
    case SWING_JProgressBar_init_3:
    case SWING_JProgressBar_init_4: {
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 1;
      swing_extra *s = sw_of(o);
      awt_comp *c = comp_of(o);
      s->min = 0; s->max = 100; s->value = 0;
      c->orientation = 0;
      if (op == SWING_JProgressBar_init_2) c->orientation = (int32_t)a0;
      else if (op == SWING_JProgressBar_init_3) { s->min = (int32_t)a0; s->max = (int32_t)a1; }
      else if (op == SWING_JProgressBar_init_4) { c->orientation = (int32_t)a0; s->min = (int32_t)a1; s->max = (int32_t)a2; }
      return 0;
    }
    case SWING_JProgressBar_getMinimum: return sw_of(o)->min;
    case SWING_JProgressBar_setMinimum: sw_of(o)->min = (int32_t)a0; return 0;
    case SWING_JProgressBar_getMaximum: return sw_of(o)->max;
    case SWING_JProgressBar_setMaximum: sw_of(o)->max = (int32_t)a0; return 0;
    case SWING_JProgressBar_getValue: return sw_of(o)->value;
    case SWING_JProgressBar_setValue: {
      swing_extra *s = sw_of(o);
      int32_t v = (int32_t)a0;
      if (v < s->min) v = s->min; if (v > s->max) v = s->max;
      if (s->value != v) { s->value = v; sw_fire_change(o); }
      return 0;
    }
    case SWING_JProgressBar_getOrientation: return comp_of(o)->orientation;
    case SWING_JProgressBar_setOrientation: comp_of(o)->orientation = (int32_t)a0; return 0;
    case SWING_JProgressBar_isStringPainted: return sw_of(o)->stringPainted;
    case SWING_JProgressBar_setStringPainted: sw_of(o)->stringPainted = a0 ? 1 : 0; return 0;
    case SWING_JProgressBar_getString: return sw_of(o)->stringText ? sw_of(o)->stringText : S("");
    case SWING_JProgressBar_setString: sw_of(o)->stringText = a0; return 0;
    case SWING_JProgressBar_isIndeterminate: return sw_of(o)->indeterminate;
    case SWING_JProgressBar_setIndeterminate: sw_of(o)->indeterminate = a0 ? 1 : 0; return 0;
    case SWING_JProgressBar_addChangeListener: comp_add_listener(o, "javax/swing/event/ChangeListener", a0); return 0;
    case SWING_JProgressBar_removeChangeListener: comp_remove_listener(o, "javax/swing/event/ChangeListener", a0); return 0;

    /* ---------------- JTable / DefaultTableModel */
    case SWING_DefaultTableModel_init:
    case SWING_DefaultTableModel_init_2:
    case SWING_DefaultTableModel_init_3:
    case SWING_DefaultTableModel_init_4: {
      sw_table_model *m = sw_table_model_of(o);
      m->cols = new_list(); m->rows = new_list();
      if (op == SWING_DefaultTableModel_init_2) {
        if (a1) { int32_t n = arr_len(a1); for (int32_t i = 0; i < n; i++) jc_list_add(m->cols, arr_get(a1, i)); }
        if (a0) {
          int32_t nr = arr_len(a0);
          for (int32_t r = 0; r < nr; r++) {
            int64_t rowarr = arr_get(a0, r);
            int64_t row = new_list();
            int32_t nc = rowarr ? arr_len(rowarr) : 0;
            for (int32_t c2 = 0; c2 < nc; c2++) jc_list_add(row, arr_get(rowarr, c2));
            while (jc_list_size(row) < jc_list_size(m->cols)) jc_list_add(row, 0);
            jc_list_add(m->rows, row);
          }
        }
      } else if (op == SWING_DefaultTableModel_init_3) {
        int32_t rc = (int32_t)a0, cc = (int32_t)a1;
        char buf[32];
        for (int32_t c2 = 0; c2 < cc; c2++) { snprintf(buf, sizeof buf, "Column%d", c2 + 1); jc_list_add(m->cols, S(buf)); }
        for (int32_t r = 0; r < rc; r++) {
          int64_t row = new_list();
          for (int32_t c2 = 0; c2 < cc; c2++) jc_list_add(row, 0);
          jc_list_add(m->rows, row);
        }
      }
      return 0;
    }
    case SWING_DefaultTableModel_getRowCount: return jc_list_size(sw_table_model_of(o)->rows);
    case SWING_DefaultTableModel_size: return jc_list_size(sw_table_model_of(o)->rows);
    case SWING_DefaultTableModel_getColumnCount: return jc_list_size(sw_table_model_of(o)->cols);
    case SWING_DefaultTableModel_getColumnName: {
      int64_t l = sw_table_model_of(o)->cols;
      int32_t i = (int32_t)a0;
      if (i < 0 || i >= jc_list_size(l)) return S("");
      int64_t v = jc_list_get(l, i);
      return v ? sw_obj_str(v) : S("");
    }
    case SWING_DefaultTableModel_getValueAt: {
      sw_table_model *m = sw_table_model_of(o);
      int32_t r = (int32_t)a0, c2 = (int32_t)a1;
      if (r < 0 || r >= jc_list_size(m->rows)) return 0;
      int64_t row = jc_list_get(m->rows, r);
      if (!row || c2 < 0 || c2 >= jc_list_size(row)) return 0;
      return jc_list_get(row, c2);
    }
    case SWING_DefaultTableModel_setValueAt: {
      sw_table_model *m = sw_table_model_of(o);
      int32_t r = (int32_t)a1, c2 = (int32_t)a2;
      if (r < 0 || r >= jc_list_size(m->rows)) return 0;
      int64_t row = jc_list_get(m->rows, r);
      while (jc_list_size(row) <= c2) jc_list_add(row, 0);
      jc_list_set(row, c2, a0);
      return 0;
    }
    case SWING_DefaultTableModel_addRow:
    case SWING_DefaultTableModel_addRow_2: {
      sw_table_model *m = sw_table_model_of(o);
      int64_t row = new_list();
      if (op == SWING_DefaultTableModel_addRow && a0) {
        int32_t n = arr_len(a0);
        for (int32_t i = 0; i < n; i++) jc_list_add(row, arr_get(a0, i));
      } else if (op == SWING_DefaultTableModel_addRow_2 && a0) {
        int32_t n = call_cb(a0, "java/util/List", "size", "()I", NULL, 0, NULL);
        for (int32_t i = 0; i < n; i++) { int64_t av[1] = {i}; jc_list_add(row, call_cb(a0, "java/util/List", "get", "(I)Ljava/lang/Object;", av, 1, NULL)); }
      }
      jc_list_add(m->rows, row);
      return 0;
    }
    case SWING_DefaultTableModel_insertRow: {
      sw_table_model *m = sw_table_model_of(o);
      int64_t row = new_list();
      if (a1) { int32_t n = arr_len(a1); for (int32_t i = 0; i < n; i++) jc_list_add(row, arr_get(a1, i)); }
      int32_t idx = (int32_t)a0;
      if (idx < 0 || idx > jc_list_size(m->rows)) idx = jc_list_size(m->rows);
      jc_list_add_at(m->rows, idx, row);
      return 0;
    }
    case SWING_DefaultTableModel_removeRow: {
      sw_table_model *m = sw_table_model_of(o);
      int32_t idx = (int32_t)a0;
      if (idx >= 0 && idx < jc_list_size(m->rows)) jc_list_remove_at(m->rows, idx);
      return 0;
    }
    case SWING_DefaultTableModel_setRowCount: {
      sw_table_model *m = sw_table_model_of(o);
      int32_t want = (int32_t)a0;
      while (jc_list_size(m->rows) > want) jc_list_remove_at(m->rows, jc_list_size(m->rows) - 1);
      while (jc_list_size(m->rows) < want) {
        int64_t row = new_list();
        for (int32_t i = 0; i < jc_list_size(m->cols); i++) jc_list_add(row, 0);
        jc_list_add(m->rows, row);
      }
      return 0;
    }
    case SWING_DefaultTableModel_setColumnCount: {
      sw_table_model *m = sw_table_model_of(o);
      int32_t want = (int32_t)a0;
      char buf[32];
      while (jc_list_size(m->cols) > want) jc_list_remove_at(m->cols, jc_list_size(m->cols) - 1);
      while (jc_list_size(m->cols) < want) {
        snprintf(buf, sizeof buf, "Column%d", jc_list_size(m->cols) + 1);
        jc_list_add(m->cols, S(buf));
      }
      for (int32_t r = 0; r < jc_list_size(m->rows); r++) {
        int64_t row = jc_list_get(m->rows, r);
        while (jc_list_size(row) < want) jc_list_add(row, 0);
        while (jc_list_size(row) > want) jc_list_remove_at(row, jc_list_size(row) - 1);
      }
      return 0;
    }
    case SWING_DefaultTableModel_addColumn:
    case SWING_DefaultTableModel_addColumn_2: {
      sw_table_model *m = sw_table_model_of(o);
      jc_list_add(m->cols, a0);
      for (int32_t r = 0; r < jc_list_size(m->rows); r++) {
        int64_t row = jc_list_get(m->rows, r);
        int64_t val = 0;
        if (op == SWING_DefaultTableModel_addColumn_2 && a1) {
          int32_t idx = jc_list_size(m->cols) - 1;
          if (idx >= 0 && idx < arr_len(a1)) val = arr_get(a1, idx);
        }
        jc_list_add(row, val);
      }
      return 0;
    }
    case SWING_DefaultTableModel_setColumnIdentifiers: {
      sw_table_model *m = sw_table_model_of(o);
      m->cols = new_list();
      if (a0) { int32_t n = arr_len(a0); for (int32_t i = 0; i < n; i++) jc_list_add(m->cols, arr_get(a0, i)); }
      return 0;
    }
    case SWING_DefaultTableModel_setDataVector: {
      sw_table_model *m = sw_table_model_of(o);
      m->rows = new_list();
      if (a0) {
        int32_t nr = arr_len(a0);
        for (int32_t r = 0; r < nr; r++) {
          int64_t rowarr = arr_get(a0, r);
          int64_t row = new_list();
          int32_t nc = rowarr ? arr_len(rowarr) : 0;
          for (int32_t c2 = 0; c2 < nc; c2++) jc_list_add(row, arr_get(rowarr, c2));
          jc_list_add(m->rows, row);
        }
      }
      return 0;
    }
    case SWING_DefaultTableModel_getDataVector: return sw_table_model_of(o)->rows;

    case SWING_JTable_init:
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 1;
      sw_of(o)->rowHeight = 16;
      sw_of(o)->selectedRow = -1;
      sw_of(o)->rowSelectionAllowed = 1;
      return 0;
    case SWING_JTable_init_2: {
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 1;
      sw_of(o)->rowHeight = 16; sw_of(o)->selectedRow = -1; sw_of(o)->rowSelectionAllowed = 1;
      int64_t m = new_obj("javax/swing/table/DefaultTableModel");
      sw_table_model *tm = sw_table_model_of(m);
      tm->cols = new_list(); tm->rows = new_list();
      if (a1) { int32_t n = arr_len(a1); for (int32_t i = 0; i < n; i++) jc_list_add(tm->cols, arr_get(a1, i)); }
      if (a0) {
        int32_t nr = arr_len(a0);
        for (int32_t r = 0; r < nr; r++) {
          int64_t rowarr = arr_get(a0, r);
          int64_t row = new_list();
          int32_t nc = rowarr ? arr_len(rowarr) : 0;
          for (int32_t c2 = 0; c2 < nc; c2++) jc_list_add(row, arr_get(rowarr, c2));
          jc_list_add(tm->rows, row);
        }
      }
      sw_of(o)->tableModel = m;
      return 0;
    }
    case SWING_JTable_init_3:
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 1;
      sw_of(o)->rowHeight = 16; sw_of(o)->selectedRow = -1; sw_of(o)->rowSelectionAllowed = 1;
      sw_of(o)->tableModel = a0;
      return 0;
    case SWING_JTable_getModel: return sw_of(o)->tableModel;
    case SWING_JTable_setModel: sw_of(o)->tableModel = a0; return 0;
    case SWING_JTable_getRowCount: return sw_table_rows(sw_of(o)->tableModel);
    case SWING_JTable_getColumnCount: return sw_table_cols(sw_of(o)->tableModel);
    case SWING_JTable_getColumnName: return sw_table_colname(sw_of(o)->tableModel, (int32_t)a0);
    case SWING_JTable_getValueAt: return sw_table_value(sw_of(o)->tableModel, (int32_t)a0, (int32_t)a1);
    case SWING_JTable_setValueAt: sw_table_set(sw_of(o)->tableModel, (int32_t)a1, (int32_t)a2, a0); return 0;
    case SWING_JTable_getSelectedRow: return sw_of(o)->selectedRow;
    case SWING_JTable_setRowSelectionAllowed: sw_of(o)->rowSelectionAllowed = a0 ? 1 : 0; return 0;
    case SWING_JTable_getRowSelectionAllowed: return sw_of(o)->rowSelectionAllowed;
    case SWING_JTable_setRowSelectionInterval: {
      sw_of(o)->selectedRow = (int32_t)a0;
      sw_fire_selection(o, (int32_t)a0, (int32_t)a1, 0);
      return 0;
    }
    case SWING_JTable_clearSelection: sw_of(o)->selectedRow = -1; return 0;
    case SWING_JTable_getRowHeight: return sw_of(o)->rowHeight;
    case SWING_JTable_setRowHeight: sw_of(o)->rowHeight = (int32_t)a0; return 0;
    case SWING_JTable_getAutoResizeMode: return sw_of(o)->autoResize;
    case SWING_JTable_setAutoResizeMode: sw_of(o)->autoResize = (int32_t)a0; return 0;
    case SWING_JTable_addListSelectionListener: comp_add_listener(o, "javax/swing/event/ListSelectionListener", a0); return 0;
    case SWING_JTable_removeListSelectionListener: comp_remove_listener(o, "javax/swing/event/ListSelectionListener", a0); return 0;
    case SWING_JTable_getTableHeader: {
      swing_extra *s = sw_of(o);
      if (!s->header) {
        int64_t h = new_obj("javax/swing/table/JTableHeader");
        sw_init_jc(h, 0, 1);
        s->header = h;
      }
      return s->header;
    }

    /* ---------------- JTabbedPane */
    case SWING_JTabbedPane_init:
    case SWING_JTabbedPane_init_2:
    case SWING_JTabbedPane_init_3: {
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 1;
      swing_extra *s = sw_of(o);
      s->tabs = new_list(); s->tabTitles = new_list(); s->tabEnabled = new_list();
      s->selectedTab = -1;
      s->tabPlacement = op == SWING_JTabbedPane_init_2 ? (int32_t)a0 : 1;
      return 0;
    }
    case SWING_JTabbedPane_addTab:
    case SWING_JTabbedPane_addTab_2:
    case SWING_JTabbedPane_add:
    case SWING_JTabbedPane_insertTab: {
      swing_extra *s = sw_of(o);
      int64_t title = a0, comp = 0;
      int32_t idx = -1;
      if (op == SWING_JTabbedPane_addTab) { comp = a1; idx = jc_list_size(s->tabs); }
      else if (op == SWING_JTabbedPane_addTab_2) { comp = a2; idx = jc_list_size(s->tabs); }
      else if (op == SWING_JTabbedPane_add) { comp = a1; idx = jc_list_size(s->tabs); }
      else { comp = a2; idx = (int32_t)a4; }
      if (idx < 0 || idx > jc_list_size(s->tabs)) idx = jc_list_size(s->tabs);
      jc_list_add_at(s->tabs, idx, comp);
      jc_list_add_at(s->tabTitles, idx, title ? title : S(""));
      jc_list_add_at(s->tabEnabled, idx, boxi(1));
      if (comp) comp_of(comp)->parent = o;
      if (s->selectedTab < 0) s->selectedTab = 0;
      return 0;
    }
    case SWING_JTabbedPane_getTabCount: return sw_of(o)->tabs ? jc_list_size(sw_of(o)->tabs) : 0;
    case SWING_JTabbedPane_getSelectedIndex: return sw_of(o)->selectedTab;
    case SWING_JTabbedPane_setSelectedIndex: {
      swing_extra *s = sw_of(o);
      int32_t n = s->tabs ? jc_list_size(s->tabs) : 0;
      int32_t idx = (int32_t)a0;
      if (idx >= 0 && idx < n && idx != s->selectedTab) {
        s->selectedTab = idx;
        sw_fire_change(o);
      }
      return 0;
    }
    case SWING_JTabbedPane_setSelectedComponent: {
      swing_extra *s = sw_of(o);
      if (s->tabs) for (int32_t i = 0; i < jc_list_size(s->tabs); i++)
        if (jc_list_get(s->tabs, i) == a0) { s->selectedTab = i; sw_fire_change(o); break; }
      return 0;
    }
    case SWING_JTabbedPane_getSelectedComponent: {
      swing_extra *s = sw_of(o);
      if (s->tabs && s->selectedTab >= 0 && s->selectedTab < jc_list_size(s->tabs))
        return jc_list_get(s->tabs, s->selectedTab);
      return 0;
    }
    case SWING_JTabbedPane_getComponentAt: {
      swing_extra *s = sw_of(o);
      int32_t i = (int32_t)a0;
      if (!s->tabs || i < 0 || i >= jc_list_size(s->tabs)) return 0;
      return jc_list_get(s->tabs, i);
    }
    case SWING_JTabbedPane_getTitleAt: {
      swing_extra *s = sw_of(o);
      int32_t i = (int32_t)a0;
      if (!s->tabTitles || i < 0 || i >= jc_list_size(s->tabTitles)) return S("");
      return jc_list_get(s->tabTitles, i);
    }
    case SWING_JTabbedPane_setTitleAt: {
      swing_extra *s = sw_of(o);
      int32_t i = (int32_t)a0;
      if (s->tabTitles && i >= 0 && i < jc_list_size(s->tabTitles)) jc_list_set(s->tabTitles, i, a1);
      return 0;
    }
    case SWING_JTabbedPane_removeTabAt: {
      swing_extra *s = sw_of(o);
      int32_t i = (int32_t)a0;
      if (s->tabs && i >= 0 && i < jc_list_size(s->tabs)) {
        jc_list_remove_at(s->tabs, i);
        jc_list_remove_at(s->tabTitles, i);
        jc_list_remove_at(s->tabEnabled, i);
        if (s->selectedTab >= jc_list_size(s->tabs)) s->selectedTab = jc_list_size(s->tabs) - 1;
      }
      return 0;
    }
    case SWING_JTabbedPane_removeAll:
      jc_list_clear(sw_of(o)->tabs); jc_list_clear(sw_of(o)->tabTitles); jc_list_clear(sw_of(o)->tabEnabled);
      sw_of(o)->selectedTab = -1;
      return 0;
    case SWING_JTabbedPane_indexOfComponent: {
      swing_extra *s = sw_of(o);
      if (s->tabs) for (int32_t i = 0; i < jc_list_size(s->tabs); i++)
        if (jc_list_get(s->tabs, i) == a0) return i;
      return -1;
    }
    case SWING_JTabbedPane_getTabPlacement: return sw_of(o)->tabPlacement;
    case SWING_JTabbedPane_setTabPlacement: sw_of(o)->tabPlacement = (int32_t)a0; return 0;
    case SWING_JTabbedPane_setEnabledAt: {
      swing_extra *s = sw_of(o);
      int32_t i = (int32_t)a0;
      if (s->tabEnabled && i >= 0 && i < jc_list_size(s->tabEnabled)) jc_list_set(s->tabEnabled, i, boxi(a1 ? 1 : 0));
      return 0;
    }
    case SWING_JTabbedPane_isEnabledAt: {
      swing_extra *s = sw_of(o);
      int32_t i = (int32_t)a0;
      if (s->tabEnabled && i >= 0 && i < jc_list_size(s->tabEnabled)) {
        int64_t b = jc_list_get(s->tabEnabled, i);
        return (int32_t)*(int64_t *)((char *)(intptr_t)b + 8);
      }
      return 1;
    }
    case SWING_JTabbedPane_addChangeListener: comp_add_listener(o, "javax/swing/event/ChangeListener", a0); return 0;
    case SWING_JTabbedPane_removeChangeListener: comp_remove_listener(o, "javax/swing/event/ChangeListener", a0); return 0;
    case SWING_JTabbedPane_doLayout: sw_layout(o); return 0;

    /* ---------------- JSplitPane */
    case SWING_JSplitPane_init:
    case SWING_JSplitPane_init_2:
    case SWING_JSplitPane_init_3:
    case SWING_JSplitPane_init_4: {
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 1;
      swing_extra *s = sw_of(o);
      s->splitOrientation = 1;
      s->dividerSize = 10;
      s->dividerLocation = -1;
      s->continuousLayout = 1;
      if (op == SWING_JSplitPane_init_2) s->splitOrientation = (int32_t)a0;
      else if (op == SWING_JSplitPane_init_3) { s->splitOrientation = (int32_t)a0; s->left = a1; s->right = a2; }
      else if (op == SWING_JSplitPane_init_4) { s->splitOrientation = (int32_t)a0; s->continuousLayout = a1 ? 1 : 0; s->left = a2; s->right = a3; }
      if (s->left) comp_of(s->left)->parent = o;
      if (s->right) comp_of(s->right)->parent = o;
      return 0;
    }
    case SWING_JSplitPane_setLeftComponent:
    case SWING_JSplitPane_setTopComponent:
      sw_of(o)->left = a0; if (a0) comp_of(a0)->parent = o; sw_of(o)->dividerLocation = -1; return 0;
    case SWING_JSplitPane_getLeftComponent:
    case SWING_JSplitPane_getTopComponent: return sw_of(o)->left;
    case SWING_JSplitPane_setRightComponent:
    case SWING_JSplitPane_setBottomComponent:
      sw_of(o)->right = a0; if (a0) comp_of(a0)->parent = o; sw_of(o)->dividerLocation = -1; return 0;
    case SWING_JSplitPane_getRightComponent:
    case SWING_JSplitPane_getBottomComponent: return sw_of(o)->right;
    case SWING_JSplitPane_setDividerLocation: {
      swing_extra *s = sw_of(o);
      s->dividerLocation = (int32_t)a0;
      return 0;
    }
    case SWING_JSplitPane_setDividerLocation_2: {
      swing_extra *s = sw_of(o);
      double f = bits_d(a0);
      int32_t total = s->splitOrientation == 1 ? comp_of(o)->h : comp_of(o)->w;
      s->dividerLocation = (int32_t)(total * f);
      return 0;
    }
    case SWING_JSplitPane_getDividerLocation: {
      sw_layout(o);
      return sw_of(o)->dividerLocation;
    }
    case SWING_JSplitPane_getDividerSize: return sw_of(o)->dividerSize;
    case SWING_JSplitPane_setDividerSize: sw_of(o)->dividerSize = (int32_t)a0; return 0;
    case SWING_JSplitPane_getOrientation: return sw_of(o)->splitOrientation;
    case SWING_JSplitPane_setOrientation: sw_of(o)->splitOrientation = (int32_t)a0; sw_of(o)->dividerLocation = -1; return 0;
    case SWING_JSplitPane_setOneTouchExpandable: sw_of(o)->oneTouch = a0 ? 1 : 0; return 0;
    case SWING_JSplitPane_isOneTouchExpandable: return sw_of(o)->oneTouch;
    case SWING_JSplitPane_setContinuousLayout: sw_of(o)->continuousLayout = a0 ? 1 : 0; return 0;
    case SWING_JSplitPane_isContinuousLayout: return sw_of(o)->continuousLayout;
    case SWING_JSplitPane_doLayout: sw_layout(o); return 0;

    /* ---------------- JMenuBar / JPopupMenu */
    case SWING_JMenuBar_init:
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 1;
      sw_of(o)->borderPainted = 1;
      return 0;
    case SWING_JMenuBar_add:
    case SWING_JMenuBar_add_2: {
      awt_comp *c = comp_of(o);
      if (!c->components) c->components = new_list();
      comp_of(a0)->parent = o;
      jc_list_add(c->components, a0);
      return a0;
    }
    case SWING_JMenuBar_getMenuCount: return comp_of(o)->components ? jc_list_size(comp_of(o)->components) : 0;
    case SWING_JMenuBar_getMenu:
    case SWING_JMenuBar_getComponentAtIndex: {
      awt_comp *c = comp_of(o);
      int32_t i = (int32_t)a0;
      if (!c->components || i < 0 || i >= jc_list_size(c->components)) return 0;
      return jc_list_get(c->components, i);
    }
    case SWING_JMenuBar_getComponentIndex: {
      awt_comp *c = comp_of(o);
      if (c->components) for (int32_t i = 0; i < jc_list_size(c->components); i++)
        if (jc_list_get(c->components, i) == a0) return i;
      return -1;
    }
    case SWING_JMenuBar_remove:
    case SWING_JMenuBar_remove_2: {
      awt_comp *c = comp_of(o);
      if (!c->components) return 0;
      int32_t idx = -1;
      if (op == SWING_JMenuBar_remove) idx = (int32_t)a0;
      else for (int32_t i = 0; i < jc_list_size(c->components); i++) if (jc_list_get(c->components, i) == a0) { idx = i; break; }
      if (idx >= 0 && idx < jc_list_size(c->components)) jc_list_remove_at(c->components, idx);
      return 0;
    }
    case SWING_JMenuBar_removeAll: if (comp_of(o)->components) jc_list_clear(comp_of(o)->components); return 0;
    case SWING_JMenuBar_setSelected: {
      sw_of(o)->selected = a0 ? 1 : 0;
      sw_of(o)->selectedElement = a0;
      if (a0) {
        for (int64_t p = comp_of(o)->parent; p; p = comp_of(p)->parent) {
          if (sw_class_is(p, "javax/swing/JFrame") || sw_class_is(p, "javax/swing/JDialog") ||
              sw_class_is(p, "javax/swing/JWindow")) {
            sw_of(p)->jmenuBar = o; break;
          }
        }
      }
      return 0;
    }
    case SWING_JMenuBar_isSelected: return sw_of(o)->selected;
    case SWING_JMenuBar_getSelected: return sw_of(o)->selectedElement;
    case SWING_JMenuBar_setBorderPainted: sw_of(o)->borderPainted = a0 ? 1 : 0; return 0;
    case SWING_JMenuBar_isBorderPainted: return sw_of(o)->borderPainted;
    case SWING_JMenuBar_doLayout: sw_layout(o); return 0;

    case SWING_JPopupMenu_init:
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 0;
      return 0;
    case SWING_JPopupMenu_add:
    case SWING_JPopupMenu_add_2: {
      awt_comp *c = comp_of(o);
      if (!c->components) c->components = new_list();
      int64_t item = a0;
      if (op == SWING_JPopupMenu_add_2) {
        item = new_obj("javax/swing/JMenuItem");
        comp_init(item, 0, 1); sw_of(item); comp_of(item)->text = a0;
      }
      comp_of(item)->parent = o;
      jc_list_add(c->components, item);
      return item;
    }
    case SWING_JPopupMenu_addSeparator: return 0;
    case SWING_JPopupMenu_getComponentCount:
      return comp_of(o)->components ? jc_list_size(comp_of(o)->components) : 0;
    case SWING_JPopupMenu_getComponent: {
      awt_comp *c = comp_of(o);
      int32_t i = (int32_t)a0;
      if (!c->components || i < 0 || i >= jc_list_size(c->components)) return 0;
      return jc_list_get(c->components, i);
    }
    case SWING_JPopupMenu_remove: {
      awt_comp *c = comp_of(o);
      if (c->components && a0 >= 0 && a0 < jc_list_size(c->components)) jc_list_remove_at(c->components, (int32_t)a0);
      return 0;
    }
    case SWING_JPopupMenu_removeAll: if (comp_of(o)->components) jc_list_clear(comp_of(o)->components); return 0;
    case SWING_JPopupMenu_show: sw_of(o)->selected = 1; return 0;
    case SWING_JPopupMenu_setVisible: sw_of(o)->selected = a0 ? 1 : 0; return 0;
    case SWING_JPopupMenu_isVisible: return sw_of(o)->selected;
    case SWING_JPopupMenu_getLabel: return comp_of(o)->text;

    /* ---------------- Borders */
    case SWING_AbstractBorder_init: comp_init(o, 0, 0); return 0;
    case SWING_Border_paintBorder:
    case SWING_AbstractBorder_paintBorder: {
      int64_t b = o;
      int64_t comp = a0, g = a1;
      int32_t x = (int32_t)a2, y = (int32_t)a3, w = (int32_t)a4, h = (int32_t)a5;
      if (!sw_class_is(b, "javax/swing/border/AbstractBorder"))
        sw_paint_border_obj(b, comp, g, x, y, w, h);
      return 0;
    }
    case SWING_Border_getBorderInsets:
    case SWING_AbstractBorder_getBorderInsets: {
      int32_t t,l,bo,r;
      sw_border_insets(o, &t, &l, &bo, &r);
      return sw_make_border_insets(t,l,bo,r);
    }
    case SWING_Border_getBorderInsets_2:
    case SWING_AbstractBorder_getBorderInsets_2: {
      int32_t t,l,bo,r;
      sw_border_insets(o, &t, &l, &bo, &r);
      int64_t ins = a1;
      if (!ins) ins = new_obj("java/awt/Insets");
      *(int64_t *)((char *)(intptr_t)ins + 8) = t;
      *(int64_t *)((char *)(intptr_t)ins + 16) = l;
      *(int64_t *)((char *)(intptr_t)ins + 24) = bo;
      *(int64_t *)((char *)(intptr_t)ins + 32) = r;
      return ins;
    }
    case SWING_Border_isBorderOpaque:
    case SWING_AbstractBorder_isBorderOpaque: return 0;
    case SWING_Border_getInteriorRectangle:
    case SWING_AbstractBorder_getInteriorRectangle: {
      int32_t t,l,bo,r;
      sw_border_insets(o, &t, &l, &bo, &r);
      int32_t x = (int32_t)a1, y = (int32_t)a2, w = (int32_t)a3, h = (int32_t)a4;
      return new_rect(x + l, y + t, w - l - r > 0 ? w - l - r : 0, h - t - bo > 0 ? h - t - bo : 0);
    }
    case SWING_Border_getInteriorRectangle_2:
    case SWING_AbstractBorder_getInteriorRectangle_2: {
      int32_t t,l,bo,r;
      sw_border_insets(a1, &t, &l, &bo, &r);
      int32_t x = (int32_t)a2, y = (int32_t)a3, w = (int32_t)a4, h = (int32_t)a5;
      return new_rect(x + l, y + t, w - l - r > 0 ? w - l - r : 0, h - t - bo > 0 ? h - t - bo : 0);
    }
    case SWING_EmptyBorder_init:
      comp_init(o, 0, 0);
      memset(sw_border_of(o), 0, sizeof(sw_border_obj));
      return 0;
    case SWING_EmptyBorder_init_2: {
      comp_init(o, 0, 0);
      sw_border_obj *b = sw_border_of(o);
      b->i0 = (int32_t)a0; b->i1 = (int32_t)a1; b->i2 = (int32_t)a2; b->i3 = (int32_t)a3;
      return 0;
    }
    case SWING_EmptyBorder_init_3: {
      comp_init(o, 0, 0);
      sw_border_obj *b = sw_border_of(o);
      if (a0) {
        b->i0 = (int32_t)*(int64_t *)((char *)(intptr_t)a0 + 8);
        b->i1 = (int32_t)*(int64_t *)((char *)(intptr_t)a0 + 16);
        b->i2 = (int32_t)*(int64_t *)((char *)(intptr_t)a0 + 24);
        b->i3 = (int32_t)*(int64_t *)((char *)(intptr_t)a0 + 32);
      }
      return 0;
    }
    case SWING_LineBorder_init:
      comp_init(o, 0, 0);
      sw_border_obj *b = sw_border_of(o);
      b->i0 = 1; b->i1 = 0; b->x0 = a0 ? a0 : make_color(0xff000000);
      return 0;
    case SWING_LineBorder_init_2:
      comp_init(o, 0, 0);
      { sw_border_obj *b = sw_border_of(o); b->i0 = (int32_t)a1; b->x0 = a0 ? a0 : make_color(0xff000000); }
      return 0;
    case SWING_LineBorder_init_3:
      comp_init(o, 0, 0);
      { sw_border_obj *b = sw_border_of(o); b->i0 = (int32_t)a1; b->i1 = a2 ? 1 : 0; b->x0 = a0 ? a0 : make_color(0xff000000); }
      return 0;
    case SWING_LineBorder_createBlackLineBorder: {
      int64_t b = new_obj("javax/swing/border/LineBorder");
      comp_init(b, 0, 0); sw_border_obj *bo = sw_border_of(b); bo->i0 = 1; bo->x0 = make_color(0xff000000);
      return b;
    }
    case SWING_LineBorder_createGrayLineBorder: {
      int64_t b = new_obj("javax/swing/border/LineBorder");
      comp_init(b, 0, 0); sw_border_obj *bo = sw_border_of(b); bo->i0 = 1; bo->x0 = make_color(0xff808080);
      return b;
    }
    case SWING_LineBorder_getLineColor: return sw_border_of(o)->x0;
    case SWING_LineBorder_getThickness: return sw_border_of(o)->i0;
    case SWING_LineBorder_getRoundedCorners: return sw_border_of(o)->i1;
    case SWING_BevelBorder_init:
    case SWING_BevelBorder_init_2:
    case SWING_BevelBorder_init_3: {
      comp_init(o, 0, 0);
      sw_border_obj *b = sw_border_of(o);
      b->i0 = (int32_t)a0;
      if (op == SWING_BevelBorder_init_3) { b->x0 = a1; b->x2 = a2; }
      return 0;
    }
    case SWING_BevelBorder_RaisedBevelBorder_init: {
      comp_init(o, 0, 0);
      sw_border_obj *b = sw_border_of(o);
      b->i0 = 0; return 0;
    }
    case SWING_BevelBorder_LoweredBevelBorder_init: {
      comp_init(o, 0, 0);
      sw_border_obj *b = sw_border_of(o);
      b->i0 = 1; return 0;
    }
    case SWING_BevelBorder_getBevelType: return sw_border_of(o)->i0;
    case SWING_BevelBorder_getHighlightOuterColor: return sw_border_of(o)->x0;
    case SWING_BevelBorder_getHighlightInnerColor: return sw_border_of(o)->x1;
    case SWING_BevelBorder_getShadowOuterColor: return sw_border_of(o)->x2;
    case SWING_BevelBorder_getShadowInnerColor: return sw_border_of(o)->x3;
    case SWING_EtchedBorder_init:
    case SWING_EtchedBorder_init_2:
    case SWING_EtchedBorder_init_3:
    case SWING_EtchedBorder_init_4:
      comp_init(o, 0, 0);
      { sw_border_obj *b = sw_border_of(o); memset(b, 0, sizeof(*b)); if (op == SWING_EtchedBorder_init_2) b->i0 = (int32_t)a0; return 0; }
    case SWING_EtchedBorder_getEtchType: return sw_border_of(o)->i0;
    case SWING_MatteBorder_init:
    case SWING_MatteBorder_init_2:
    case SWING_MatteBorder_init_3:
    case SWING_MatteBorder_init_4: {
      comp_init(o, 0, 0);
      sw_border_obj *b = sw_border_of(o);
      if (op == SWING_MatteBorder_init || op == SWING_MatteBorder_init_2) {
        b->i0 = (int32_t)a0; b->i1 = (int32_t)a1; b->i2 = (int32_t)a2; b->i3 = (int32_t)a3;
        if (op == SWING_MatteBorder_init) b->x0 = a4; else b->x1 = a4;
      } else {
        if (a0) {
          b->i0 = (int32_t)*(int64_t *)((char *)(intptr_t)a0 + 8);
          b->i1 = (int32_t)*(int64_t *)((char *)(intptr_t)a0 + 16);
          b->i2 = (int32_t)*(int64_t *)((char *)(intptr_t)a0 + 24);
          b->i3 = (int32_t)*(int64_t *)((char *)(intptr_t)a0 + 32);
        }
        if (op == SWING_MatteBorder_init_3) b->x0 = a1; else b->x1 = a1;
      }
      return 0;
    }
    case SWING_CompoundBorder_init:
      comp_init(o, 0, 0); memset(sw_border_of(o), 0, sizeof(sw_border_obj)); return 0;
    case SWING_CompoundBorder_init_2: {
      comp_init(o, 0, 0);
      sw_border_obj *b = sw_border_of(o);
      b->x0 = a0; b->x1 = a1;
      return 0;
    }
    case SWING_CompoundBorder_getOutsideBorder: return sw_border_of(o)->x0;
    case SWING_CompoundBorder_getInsideBorder: return sw_border_of(o)->x1;
    case SWING_TitledBorder_init:
    case SWING_TitledBorder_init_2:
    case SWING_TitledBorder_init_3:
    case SWING_TitledBorder_init_4:
    case SWING_TitledBorder_init_5:
    case SWING_TitledBorder_init_6:
    case SWING_TitledBorder_init_7: {
      comp_init(o, 0, 0);
      sw_border_obj *b = sw_border_of(o);
      memset(b, 0, sizeof(*b));
      if (op == SWING_TitledBorder_init) b->x1 = a0;
      else if (op == SWING_TitledBorder_init_2) b->x0 = a0;
      else if (op == SWING_TitledBorder_init_3) { b->x0 = a0; b->x1 = a1; }
      else if (op == SWING_TitledBorder_init_4) { b->x0 = a0; b->x1 = a1; b->i0 = (int32_t)a2; }
      else if (op == SWING_TitledBorder_init_5) { b->x0 = a0; b->x1 = a1; b->i0 = (int32_t)a2; b->i1 = (int32_t)a3; }
      else if (op == SWING_TitledBorder_init_6) { b->x0 = a0; b->x1 = a1; b->i0 = (int32_t)a2; b->i1 = (int32_t)a3; b->x3 = a4; }
      else { b->x0 = a0; b->x1 = a1; b->i0 = (int32_t)a2; b->i1 = (int32_t)a3; b->x3 = a4; b->x2 = a5; }
      return 0;
    }
    case SWING_TitledBorder_getBorder:
    case SWING_TitledBorder_getBorder_2: return sw_border_of(o)->x0;
    case SWING_TitledBorder_getTitle: return sw_border_of(o)->x1;
    case SWING_TitledBorder_setTitle: sw_border_of(o)->x1 = a0; return 0;
    case SWING_TitledBorder_getTitleColor: return sw_border_of(o)->x2;
    case SWING_TitledBorder_setTitleColor: sw_border_of(o)->x2 = a0; return 0;
    case SWING_TitledBorder_getTitleFont: return sw_border_of(o)->x3;
    case SWING_TitledBorder_setTitleFont: sw_border_of(o)->x3 = a0; return 0;
    case SWING_TitledBorder_getTitleJustification: return sw_border_of(o)->i0;
    case SWING_TitledBorder_getTitlePosition: return sw_border_of(o)->i1;
    case SWING_TitledBorder_setTitleJustification: sw_border_of(o)->i0 = (int32_t)a0; return 0;
    case SWING_TitledBorder_setTitlePosition: sw_border_of(o)->i1 = (int32_t)a0; return 0;
    case SWING_TitledBorder_getDefaultTitleFont: return default_font();

    /* ---------------- ImageIcon */
    case SWING_ImageIcon_init:
      comp_init(o, 0, 0);
      memset(sw_icon_of(o), 0, sizeof(sw_icon_obj));
      sw_icon_of(o)->status = 8;
      return 0;
    case SWING_ImageIcon_init_2:
    case SWING_ImageIcon_init_3:
    case SWING_ImageIcon_init_4:
    case SWING_ImageIcon_init_5:
      comp_init(o, 0, 0);
      memset(sw_icon_of(o), 0, sizeof(sw_icon_obj));
      if (op == SWING_ImageIcon_init_2) sw_icon_of(o)->description = a0;
      else if (op == SWING_ImageIcon_init_4) {
        sw_icon_of(o)->image = a0;
        if (a0 && sw_class_is(a0, "java/awt/image/BufferedImage")) sw_icon_of(o)->status = 8;
      } else if (op == SWING_ImageIcon_init_5) {
        sw_icon_of(o)->image = a0; sw_icon_of(o)->description = a1; sw_icon_of(o)->status = 8;
      }
      return 0;
    case SWING_ImageIcon_getIconWidth: {
      int64_t img = sw_icon_of(o)->image;
      return img && sw_class_is(img, "java/awt/image/BufferedImage") ? image_of(img)->w : 0;
    }
    case SWING_ImageIcon_getIconHeight: {
      int64_t img = sw_icon_of(o)->image;
      return img && sw_class_is(img, "java/awt/image/BufferedImage") ? image_of(img)->h : 0;
    }
    case SWING_ImageIcon_paintIcon: {
      int64_t img = sw_icon_of(o)->image;
      if (img && sw_class_is(img, "java/awt/image/BufferedImage")) {
        awt_image *im = image_of(img);
        j2d_draw_image_impl(gfx_of(a1), img, (int32_t)a2, (int32_t)a3, im->w, im->h, 0, 0);
      }
      return 0;
    }
    case SWING_ImageIcon_getImage: return sw_icon_of(o)->image;
    case SWING_ImageIcon_getDescription: return sw_icon_of(o)->description;
    case SWING_ImageIcon_setDescription: sw_icon_of(o)->description = a0; return 0;
    case SWING_ImageIcon_getImageLoadStatus: return sw_icon_of(o)->status;
    case SWING_Icon_paintIcon: {
      if (sw_class_is(o, "javax/swing/ImageIcon")) {
        int64_t img = sw_icon_of(o)->image;
        if (img && sw_class_is(img, "java/awt/image/BufferedImage")) {
          awt_image *im = image_of(img);
          j2d_draw_image_impl(gfx_of(a1), img, (int32_t)a2, (int32_t)a3, im->w, im->h, 0, 0);
        }
        return 0;
      }
      return call_cb(o, "javax/swing/Icon", "paintIcon", "(Ljava/awt/Component;Ljava/awt/Graphics;II)V",
                     (int64_t[]){a0, a1, a2, a3}, 4, NULL);
    }
    case SWING_Icon_getIconWidth: {
      if (sw_class_is(o, "javax/swing/ImageIcon")) {
        int64_t img = sw_icon_of(o)->image;
        return img && sw_class_is(img, "java/awt/image/BufferedImage") ? image_of(img)->w : 0;
      }
      return call_cb(o, "javax/swing/Icon", "getIconWidth", "()I", NULL, 0, NULL);
    }
    case SWING_Icon_getIconHeight: {
      if (sw_class_is(o, "javax/swing/ImageIcon")) {
        int64_t img = sw_icon_of(o)->image;
        return img && sw_class_is(img, "java/awt/image/BufferedImage") ? image_of(img)->h : 0;
      }
      return call_cb(o, "javax/swing/Icon", "getIconHeight", "()I", NULL, 0, NULL);
    }

    /* ---------------- ButtonGroup / ButtonModel */
    case SWING_ButtonGroup_init:
      { sw_group_obj *g = (sw_group_obj *)state8(o, sizeof(sw_group_obj)); memset(g, 0, sizeof(*g)); g->buttons = new_list(); }
      return 0;
    case SWING_ButtonGroup_add: {
      sw_group_obj *g = (sw_group_obj *)sw_group_of(o);
      if (!g->buttons) g->buttons = new_list();
      for (int32_t i = 0; i < jc_list_size(g->buttons); i++) if (jc_list_get(g->buttons, i) == a0) return 0;
      jc_list_add(g->buttons, a0);
      sw_of(a0)->buttonGroup = o;
      if (sw_of(a0)->selected) g->selected = a0;
      return 0;
    }
    case SWING_ButtonGroup_remove: {
      sw_group_obj *g = (sw_group_obj *)sw_group_of(o);
      if (!g->buttons) return 0;
      for (int32_t i = 0; i < jc_list_size(g->buttons); i++) if (jc_list_get(g->buttons, i) == a0) {
        jc_list_remove_at(g->buttons, i);
        sw_of(a0)->buttonGroup = 0;
        if (g->selected == a0) g->selected = 0;
        break;
      }
      return 0;
    }
    case SWING_ButtonGroup_getButtonCount: {
      sw_group_obj *g = (sw_group_obj *)sw_group_of(o);
      return g->buttons ? jc_list_size(g->buttons) : 0;
    }
    case SWING_ButtonGroup_getSelection: {
      sw_group_obj *g = (sw_group_obj *)sw_group_of(o);
      if (!g->selected) return 0;
      swing_extra *bs = sw_of(g->selected);
      if (!bs->buttonModel) {
        int64_t m = new_obj("javax/swing/DefaultButtonModel");
        sw_button_model *bm = (sw_button_model *)state8(m, sizeof(sw_button_model));
        bm->owner = g->selected; bm->enabled = comp_of(g->selected)->enabled; bm->selected = bs->selected;
        bm->actionCommand = comp_of(g->selected)->actionCommand;
        bs->buttonModel = m;
      }
      return bs->buttonModel;
    }
    case SWING_ButtonGroup_setSelected: {
      sw_group_obj *g = (sw_group_obj *)sw_group_of(o);
      if (!g->buttons) return 0;
      for (int32_t i = 0; i < jc_list_size(g->buttons); i++) {
        int64_t b = jc_list_get(g->buttons, i);
        int64_t m = sw_of(b)->buttonModel;
        if ((a0 && m == a0) || (!a0 && b == g->selected)) {
          sw_set_selected(b, a1 ? 1 : 0, 1);
          if (a1) g->selected = b;
          break;
        }
      }
      return 0;
    }
    case SWING_ButtonGroup_isSelected: {
      sw_group_obj *g = (sw_group_obj *)sw_group_of(o);
      if (!g->buttons) return 0;
      for (int32_t i = 0; i < jc_list_size(g->buttons); i++) {
        int64_t b = jc_list_get(g->buttons, i);
        if (sw_of(b)->buttonModel == a0) return sw_of(b)->selected;
      }
      return 0;
    }
    case SWING_ButtonGroup_clearSelection: {
      sw_group_obj *g = (sw_group_obj *)sw_group_of(o);
      if (g->selected) { sw_set_selected(g->selected, 0, 1); g->selected = 0; }
      return 0;
    }
    case SWING_ButtonGroup_getElements: return 0;

    case SWING_DefaultButtonModel_init: {
      comp_init(o, 0, 0);
      sw_button_model *m = (sw_button_model *)state8(o, sizeof(sw_button_model));
      memset(m, 0, sizeof(*m));
      m->enabled = 1;
      m->listeners = new_map();
      return 0;
    }
    case SWING_DefaultButtonModel_isSelected: return ((sw_button_model *)state8(o, sizeof(sw_button_model)))->selected;
    case SWING_DefaultButtonModel_setSelected: {
      sw_button_model *m = (sw_button_model *)state8(o, sizeof(sw_button_model));
      m->selected = a0 ? 1 : 0;
      if (m->owner) sw_set_selected(m->owner, m->selected, 1);
      return 0;
    }
    case SWING_DefaultButtonModel_isPressed: return ((sw_button_model *)state8(o, sizeof(sw_button_model)))->pressed;
    case SWING_DefaultButtonModel_setPressed: ((sw_button_model *)state8(o, sizeof(sw_button_model)))->pressed = a0 ? 1 : 0; return 0;
    case SWING_DefaultButtonModel_isArmed: return ((sw_button_model *)state8(o, sizeof(sw_button_model)))->armed;
    case SWING_DefaultButtonModel_setArmed: ((sw_button_model *)state8(o, sizeof(sw_button_model)))->armed = a0 ? 1 : 0; return 0;
    case SWING_DefaultButtonModel_isEnabled: return ((sw_button_model *)state8(o, sizeof(sw_button_model)))->enabled;
    case SWING_DefaultButtonModel_setEnabled: ((sw_button_model *)state8(o, sizeof(sw_button_model)))->enabled = a0 ? 1 : 0; return 0;
    case SWING_DefaultButtonModel_setActionCommand: ((sw_button_model *)state8(o, sizeof(sw_button_model)))->actionCommand = a0; return 0;
    case SWING_DefaultButtonModel_getActionCommand: return ((sw_button_model *)state8(o, sizeof(sw_button_model)))->actionCommand;
    case SWING_DefaultButtonModel_setGroup: ((sw_button_model *)state8(o, sizeof(sw_button_model)))->group = a0; return 0;
    case SWING_DefaultButtonModel_addActionListener: comp_add_listener(o, "java/awt/event/ActionListener", a0); return 0;
    case SWING_DefaultButtonModel_removeActionListener: comp_remove_listener(o, "java/awt/event/ActionListener", a0); return 0;
    case SWING_DefaultButtonModel_addItemListener: comp_add_listener(o, "java/awt/event/ItemListener", a0); return 0;
    case SWING_DefaultButtonModel_removeItemListener: comp_remove_listener(o, "java/awt/event/ItemListener", a0); return 0;
    case SWING_DefaultButtonModel_addChangeListener: comp_add_listener(o, "javax/swing/event/ChangeListener", a0); return 0;
    case SWING_DefaultButtonModel_removeChangeListener: comp_remove_listener(o, "javax/swing/event/ChangeListener", a0); return 0;

    /* ---------------- AbstractAction / Action */
    case SWING_AbstractAction_init:
    case SWING_AbstractAction_init_2:
    case SWING_AbstractAction_init_3: {
      comp_init(o, 0, 0);
      sw_action_obj *a = sw_action_of(o);
      memset(a, 0, sizeof(*a));
      a->values = new_map(); a->listeners = new_list(); a->enabled = 1;
      if (op == SWING_AbstractAction_init_2) jc_map_put(a->values, S("Name"), a0);
      if (op == SWING_AbstractAction_init_3) {
        jc_map_put(a->values, S("Name"), a0);
        jc_map_put(a->values, S("SmallIcon"), a1);
      }
      return 0;
    }
    case SWING_AbstractAction_actionPerformed: {
      sw_action_obj *a = sw_action_of(o);
      for (int32_t i = 0; i < jc_list_size(a->listeners); i++) {
        int64_t l = jc_list_get(a->listeners, i);
        call_cb(l, "java/awt/event/ActionListener", "actionPerformed",
                "(Ljava/awt/event/ActionEvent;)V", &a0, 1, NULL);
      }
      return 0;
    }
    case SWING_AbstractAction_getValue: return jc_map_get(sw_action_of(o)->values, a0);
    case SWING_AbstractAction_putValue: {
      sw_action_obj *a = sw_action_of(o);
      if (a0) jc_map_put(a->values, a0, a1);
      if (a0 && jc_obj_equals(a0, S("Enabled"))) a->enabled = a1 && jc_obj_equals(a1, boxi(1));
      return 0;
    }
    case SWING_AbstractAction_isEnabled: return sw_action_of(o)->enabled;
    case SWING_AbstractAction_setEnabled: sw_action_of(o)->enabled = a0 ? 1 : 0; return 0;
    case SWING_AbstractAction_addPropertyChangeListener:
    case SWING_AbstractAction_removePropertyChangeListener: return 0;
    case SWING_AbstractAction_addActionListener: {
      sw_action_obj *a = sw_action_of(o);
      jc_list_add(a->listeners, a0); return 0;
    }
    case SWING_AbstractAction_removeActionListener: {
      sw_action_obj *a = sw_action_of(o);
      for (int32_t i = 0; i < jc_list_size(a->listeners); i++)
        if (jc_list_get(a->listeners, i) == a0) { jc_list_remove_at(a->listeners, i); break; }
      return 0;
    }
    case SWING_AbstractAction_getActionListeners: {
      sw_action_obj *a = sw_action_of(o);
      int32_t n = a->listeners ? jc_list_size(a->listeners) : 0;
      int64_t arr = new_array_ref("[Ljava/awt/event/ActionListener;", n);
      for (int32_t i = 0; i < n; i++) arr_set(arr, i, jc_list_get(a->listeners, i));
      return arr;
    }

    /* ---------------- Swing events */
    case SWING_ChangeEvent_init:
      jc_evt_init(o, a0);
      return 0;
    case SWING_ListSelectionEvent_init:
    case SWING_ListSelectionEvent_init_2: {
      jc_evt_init(o, a0);
      sw_lse_obj *l = sw_lse_of(o);
      l->first = (int32_t)a1; l->last = (int32_t)a2;
      l->adjusting = op == SWING_ListSelectionEvent_init_2 ? (a3 ? 1 : 0) : 0;
      return 0;
    }
    case SWING_ListSelectionEvent_getFirstIndex: return sw_lse_of(o)->first;
    case SWING_ListSelectionEvent_getLastIndex: return sw_lse_of(o)->last;
    case SWING_ListSelectionEvent_getValueIsAdjusting: return sw_lse_of(o)->adjusting;

    /* ---------------- SwingUtilities */
    case SWING_SwingUtilities_invokeLater:
      awt_dispatch(AWT_EventQueue_invokeLater, 0, a0, 0,0,0,0,0,0,0,0,0,0,0,0,0);
      return 0;
    case SWING_SwingUtilities_invokeAndWait:
      awt_dispatch(AWT_EventQueue_invokeAndWait, 0, a0, 0,0,0,0,0,0,0,0,0,0,0,0,0);
      return 0;
    case SWING_SwingUtilities_isEventDispatchThread:
      return awt_dispatch(AWT_EventQueue_isDispatchThread, 0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0);
    case SWING_SwingUtilities_isLeftMouseButton:
    case SWING_SwingUtilities_isMiddleMouseButton:
    case SWING_SwingUtilities_isRightMouseButton: {
      int32_t btn = (int32_t)awt_dispatch(AWT_MouseEvent_getButton, a0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0);
      int32_t want = op == SWING_SwingUtilities_isLeftMouseButton ? 1 :
                     op == SWING_SwingUtilities_isMiddleMouseButton ? 2 : 3;
      return btn == want;
    }
    case SWING_SwingUtilities_updateComponentTreeUI: {
      awt_comp *c = comp_of(a0);
      if (c && c->components) for (int32_t i = 0; i < jc_list_size(c->components); i++)
        awt_dispatch(SWING_SwingUtilities_updateComponentTreeUI, 0, jc_list_get(c->components, i), 0,0,0,0,0,0,0,0,0,0,0,0,0);
      return 0;
    }
    case SWING_SwingUtilities_getRoot: {
      int64_t cur = a0;
      while (cur) {
        int64_t p = comp_of(cur)->parent;
        if (!p) break;
        cur = p;
      }
      return cur;
    }
    case SWING_SwingUtilities_getWindowAncestor: {
      int64_t cur = a0 ? comp_of(a0)->parent : 0;
      while (cur) {
        if (sw_class_is(cur, "java/awt/Window") || sw_class_is(cur, "java/awt/Frame") ||
            sw_class_is(cur, "java/awt/Dialog") || sw_class_is(cur, "javax/swing/JFrame") ||
            sw_class_is(cur, "javax/swing/JDialog") || sw_class_is(cur, "javax/swing/JWindow"))
          return cur;
        cur = comp_of(cur)->parent;
      }
      return 0;
    }
    case SWING_SwingUtilities_getAncestorOfClass: {
      int64_t cur = a0;
      while (cur) {
        if ((int64_t)(intptr_t)jc_class_of(cur) == a1) return cur;
        cur = comp_of(cur)->parent;
      }
      return 0;
    }
    case SWING_SwingUtilities_convertPoint:
    case SWING_SwingUtilities_convertPoint_2: {
      int32_t x, y;
      if (op == SWING_SwingUtilities_convertPoint_2) {
        x = point_x(a1); y = point_y(a1);
      } else { x = (int32_t)a1; y = (int32_t)a2; }
      int64_t src = a0, dst = op == SWING_SwingUtilities_convertPoint_2 ? a2 : a3;
      int32_t sx = x, sy = y;
      for (int64_t p = src; p; p = comp_of(p)->parent) { awt_comp *pc = comp_of(p); sx += pc->x; sy += pc->y; }
      for (int64_t p = dst; p; p = comp_of(p)->parent) { awt_comp *pc = comp_of(p); sx -= pc->x; sy -= pc->y; }
      return new_point(sx, sy);
    }

    /* ---------------- UIManager / UIDefaults / LookAndFeel */
    case SWING_UIManager_setLookAndFeel:
    case SWING_UIManager_setLookAndFeel_2:
    case SWING_UIManager_installLookAndFeel: return 0;
    case SWING_UIManager_getCrossPlatformLookAndFeelClassName:
    case SWING_UIManager_getSystemLookAndFeelClassName:
    case SWING_UIManager_getLookAndFeelClassName:
      return S("javax.swing.plaf.metal.MetalLookAndFeel");
    case SWING_UIManager_put:
      jc_map_put(sw_ui_defaults_obj(), a0, a1); return 0;
    case SWING_UIManager_get:
      return jc_map_get(sw_ui_defaults_obj(), a0);
    case SWING_UIManager_getDefaults: return sw_ui_defaults_obj();
    case SWING_UIManager_getString: {
      int64_t v = jc_map_get(sw_ui_defaults_obj(), a0);
      if (!v) v = sw_obj_str(a0);
      return sw_obj_str(v);
    }
    case SWING_UIManager_getColor: {
      int64_t v = jc_map_get(sw_ui_defaults_obj(), a0);
      if (v && sw_class_is(v, "java/awt/Color")) return v;
      return make_color(0xffeeeeee);
    }
    case SWING_UIManager_getFont: {
      int64_t v = jc_map_get(sw_ui_defaults_obj(), a0);
      if (v && sw_class_is(v, "java/awt/Font")) return v;
      return default_font();
    }
    case SWING_UIManager_getIcon: return jc_map_get(sw_ui_defaults_obj(), a0);
    case SWING_UIManager_getInt: {
      int64_t v = jc_map_get(sw_ui_defaults_obj(), a0);
      if (v && sw_class_is(v, "java/lang/Integer")) return *(int32_t *)((char *)(intptr_t)v + 8);
      return 0;
    }
    case SWING_UIDefaults_init: jc_map_init(o); return 0;
    case SWING_UIDefaults_getColor: {
      int64_t v = jc_map_get(o, a0);
      return v ? v : make_color(0xffeeeeee);
    }
    case SWING_UIDefaults_getFont: {
      int64_t v = jc_map_get(o, a0);
      return v ? v : default_font();
    }
    case SWING_UIDefaults_getIcon: return jc_map_get(o, a0);
    case SWING_UIDefaults_getString: {
      int64_t v = jc_map_get(o, a0);
      return v ? sw_obj_str(v) : sw_obj_str(a0);
    }
    case SWING_UIDefaults_getInt: {
      int64_t v = jc_map_get(o, a0);
      if (v && sw_class_is(v, "java/lang/Integer")) return *(int32_t *)((char *)(intptr_t)v + 8);
      return 0;
    }
    case SWING_UIDefaults_getBoolean: {
      int64_t v = jc_map_get(o, a0);
      if (v && sw_class_is(v, "java/lang/Boolean")) return *(int32_t *)((char *)(intptr_t)v + 8);
      return 0;
    }
    case SWING_LookAndFeel_init:
    case SWING_BasicLookAndFeel_init:
    case SWING_MetalLookAndFeel_init:
    case SWING_ComponentUI_init:
      comp_init(o, 0, 0); return 0;
    case SWING_LookAndFeel_getName: return S("Metal");
    case SWING_LookAndFeel_getID: return S("Metal");
    case SWING_LookAndFeel_getDescription: return S("Metal Look and Feel");
    case SWING_LookAndFeel_isNativeLookAndFeel: return 0;
    case SWING_LookAndFeel_isSupportedLookAndFeel: return 1;
    case SWING_LookAndFeel_initialize:
    case SWING_LookAndFeel_uninitialize: return 0;

    /* ---------------- KeyStroke */
    case SWING_KeyStroke_getKeyStroke:
    case SWING_KeyStroke_getKeyStroke_2:
    case SWING_KeyStroke_getKeyStroke_3:
    case SWING_KeyStroke_getKeyStroke_4:
    case SWING_KeyStroke_getKeyStroke_5:
    case SWING_KeyStroke_getKeyStroke_6: {
      int64_t ks = new_obj("javax/swing/KeyStroke");
      comp_init(ks, 0, 0);
      int64_t *st = (int64_t *)state8(ks, 24);
      st[0] = 0; st[1] = 0; st[2] = 0;
      if (op == SWING_KeyStroke_getKeyStroke_2) { ((int32_t *)st)[0] = (int32_t)a0; }
      else if (op == SWING_KeyStroke_getKeyStroke_3) { ((int32_t *)st)[0] = (int32_t)a0; ((int32_t *)st)[1] = a1 ? 1 : 0; }
      else if (op == SWING_KeyStroke_getKeyStroke_4) { ((int32_t *)st)[0] = (int32_t)a0; ((int32_t *)st)[1] = (int32_t)a1; }
      else if (op == SWING_KeyStroke_getKeyStroke_5) { ((int32_t *)st)[0] = (int32_t)a0; ((int32_t *)st)[1] = (int32_t)a1; ((int32_t *)st)[2] = a2 ? 1 : 0; }
      else if (op == SWING_KeyStroke_getKeyStroke_6) {
        int64_t code = awt_dispatch(AWT_KeyEvent_getKeyCode, a0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0);
        int64_t mods = awt_dispatch(AWT_InputEvent_getModifiersEx, a0, 0,0,0,0,0,0,0,0,0,0,0,0,0,0);
        ((int32_t *)st)[0] = (int32_t)code; ((int32_t *)st)[1] = (int32_t)mods;
      }
      return ks;
    }
    case SWING_KeyStroke_getKeyCode: {
      int64_t *st = (int64_t *)state8(o, 24); return ((int32_t *)st)[0];
    }
    case SWING_KeyStroke_getModifiers: {
      int64_t *st = (int64_t *)state8(o, 24); return ((int32_t *)st)[1];
    }
    case SWING_KeyStroke_getKeyChar: {
      int64_t *st = (int64_t *)state8(o, 24); return ((int32_t *)st)[0];
    }
    case SWING_KeyStroke_toString: {
      int64_t *st = (int64_t *)state8(o, 24);
      char buf[64];
      snprintf(buf, sizeof buf, "KeyStroke[mods=%d,code=%d]", ((int32_t *)st)[1], ((int32_t *)st)[0]);
      return S(buf);
    }
    /* ---------------- interface dispatch forwarding */
    case SWING_Action_getValue:
      if (sw_class_is(o, "javax/swing/AbstractAction")) return jc_map_get(sw_action_of(o)->values, a0);
      { int64_t av[1] = {a0}; return call_cb(o, "javax/swing/Action", "getValue", "(Ljava/lang/String;)Ljava/lang/Object;", av, 1, NULL); }
    case SWING_Action_putValue:
      if (sw_class_is(o, "javax/swing/AbstractAction")) {
        sw_action_obj *ac = sw_action_of(o);
        if (a0) jc_map_put(ac->values, a0, a1);
        return 0;
      }
      call_cb(o, "javax/swing/Action", "putValue", "(Ljava/lang/String;Ljava/lang/Object;)V", (int64_t[]){a0, a1}, 2, NULL);
      return 0;
    case SWING_Action_isEnabled:
      if (sw_class_is(o, "javax/swing/AbstractAction")) return sw_action_of(o)->enabled;
      return call_cb(o, "javax/swing/Action", "isEnabled", "()Z", NULL, 0, NULL);
    case SWING_Action_setEnabled:
      if (sw_class_is(o, "javax/swing/AbstractAction")) { sw_action_of(o)->enabled = a0 ? 1 : 0; return 0; }
      call_cb(o, "javax/swing/Action", "setEnabled", "(Z)V", &a0, 1, NULL);
      return 0;
    case SWING_Action_actionPerformed:
      if (sw_class_is(o, "javax/swing/AbstractAction")) {
        sw_action_obj *ac = sw_action_of(o);
        for (int32_t i = 0; i < jc_list_size(ac->listeners); i++) {
          int64_t l = jc_list_get(ac->listeners, i);
          call_cb(l, "java/awt/event/ActionListener", "actionPerformed", "(Ljava/awt/event/ActionEvent;)V", &a0, 1, NULL);
        }
        return 0;
      }
      call_cb(o, "javax/swing/Action", "actionPerformed", "(Ljava/awt/event/ActionEvent;)V", &a0, 1, NULL);
      return 0;

    case SWING_ButtonModel_isSelected:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) return ((sw_button_model *)state8(o, sizeof(sw_button_model)))->selected;
      return call_cb(o, "javax/swing/ButtonModel", "isSelected", "()Z", NULL, 0, NULL);
    case SWING_ButtonModel_setSelected:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) {
        sw_button_model *m = (sw_button_model *)state8(o, sizeof(sw_button_model));
        m->selected = a0 ? 1 : 0;
        if (m->owner) sw_set_selected(m->owner, m->selected, 1);
        return 0;
      }
      call_cb(o, "javax/swing/ButtonModel", "setSelected", "(Z)V", &a0, 1, NULL); return 0;
    case SWING_ButtonModel_isPressed:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) return ((sw_button_model *)state8(o, sizeof(sw_button_model)))->pressed;
      return call_cb(o, "javax/swing/ButtonModel", "isPressed", "()Z", NULL, 0, NULL);
    case SWING_ButtonModel_setPressed:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) { ((sw_button_model *)state8(o, sizeof(sw_button_model)))->pressed = a0 ? 1 : 0; return 0; }
      call_cb(o, "javax/swing/ButtonModel", "setPressed", "(Z)V", &a0, 1, NULL); return 0;
    case SWING_ButtonModel_isArmed:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) return ((sw_button_model *)state8(o, sizeof(sw_button_model)))->armed;
      return call_cb(o, "javax/swing/ButtonModel", "isArmed", "()Z", NULL, 0, NULL);
    case SWING_ButtonModel_setArmed:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) { ((sw_button_model *)state8(o, sizeof(sw_button_model)))->armed = a0 ? 1 : 0; return 0; }
      call_cb(o, "javax/swing/ButtonModel", "setArmed", "(Z)V", &a0, 1, NULL); return 0;
    case SWING_ButtonModel_isEnabled:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) return ((sw_button_model *)state8(o, sizeof(sw_button_model)))->enabled;
      return call_cb(o, "javax/swing/ButtonModel", "isEnabled", "()Z", NULL, 0, NULL);
    case SWING_ButtonModel_setEnabled:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) { ((sw_button_model *)state8(o, sizeof(sw_button_model)))->enabled = a0 ? 1 : 0; return 0; }
      call_cb(o, "javax/swing/ButtonModel", "setEnabled", "(Z)V", &a0, 1, NULL); return 0;
    case SWING_ButtonModel_isRollover:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) return ((sw_button_model *)state8(o, sizeof(sw_button_model)))->rollover;
      return call_cb(o, "javax/swing/ButtonModel", "isRollover", "()Z", NULL, 0, NULL);
    case SWING_ButtonModel_setRollover:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) { ((sw_button_model *)state8(o, sizeof(sw_button_model)))->rollover = a0 ? 1 : 0; return 0; }
      call_cb(o, "javax/swing/ButtonModel", "setRollover", "(Z)V", &a0, 1, NULL); return 0;
    case SWING_ButtonModel_setActionCommand:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) { ((sw_button_model *)state8(o, sizeof(sw_button_model)))->actionCommand = a0; return 0; }
      call_cb(o, "javax/swing/ButtonModel", "setActionCommand", "(Ljava/lang/String;)V", &a0, 1, NULL); return 0;
    case SWING_ButtonModel_getActionCommand:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) return ((sw_button_model *)state8(o, sizeof(sw_button_model)))->actionCommand;
      return call_cb(o, "javax/swing/ButtonModel", "getActionCommand", "()Ljava/lang/String;", NULL, 0, NULL);
    case SWING_ButtonModel_setGroup:
      if (sw_class_is(o, "javax/swing/DefaultButtonModel")) { ((sw_button_model *)state8(o, sizeof(sw_button_model)))->group = a0; return 0; }
      call_cb(o, "javax/swing/ButtonModel", "setGroup", "(Ljavax/swing/ButtonGroup;)V", &a0, 1, NULL); return 0;
    case SWING_ButtonModel_addActionListener: comp_add_listener(o, "java/awt/event/ActionListener", a0); return 0;
    case SWING_ButtonModel_removeActionListener: comp_remove_listener(o, "java/awt/event/ActionListener", a0); return 0;
    case SWING_ButtonModel_addItemListener: comp_add_listener(o, "java/awt/event/ItemListener", a0); return 0;
    case SWING_ButtonModel_removeItemListener: comp_remove_listener(o, "java/awt/event/ItemListener", a0); return 0;
    case SWING_ButtonModel_addChangeListener: comp_add_listener(o, "javax/swing/event/ChangeListener", a0); return 0;
    case SWING_ButtonModel_removeChangeListener: comp_remove_listener(o, "javax/swing/event/ChangeListener", a0); return 0;

    case SWING_ListModel_getSize: return (int32_t)sw_model_size(o);
    case SWING_ListModel_getElementAt: return sw_model_get(o, (int32_t)a0);
    case SWING_ListModel_addListDataListener:
    case SWING_ListModel_removeListDataListener: return 0;
    case SWING_ComboBoxModel_getSelectedItem:
      if (sw_class_is(o, "javax/swing/DefaultComboBoxModel")) {
        sw_list_model *m = sw_list_model_of(o);
        if (m->selectedItem) return m->selectedItem;
        if (m->selectedIndex >= 0 && m->selectedIndex < jc_list_size(m->items)) return jc_list_get(m->items, m->selectedIndex);
        return 0;
      }
      return call_cb(o, "javax/swing/ComboBoxModel", "getSelectedItem", "()Ljava/lang/Object;", NULL, 0, NULL);
    case SWING_ComboBoxModel_setSelectedItem:
      if (sw_class_is(o, "javax/swing/DefaultComboBoxModel")) {
        sw_list_model *m = sw_list_model_of(o);
        m->selectedItem = a0; m->selectedIndex = -1;
        for (int32_t i = 0; i < jc_list_size(m->items); i++)
          if (jc_obj_equals(jc_list_get(m->items, i), a0)) { m->selectedIndex = i; break; }
        return 0;
      }
      call_cb(o, "javax/swing/ComboBoxModel", "setSelectedItem", "(Ljava/lang/Object;)V", &a0, 1, NULL); return 0;

    case SWING_BoundedRangeModel_getMinimum:
      if (sw_class_is(o, "javax/swing/JScrollBar")) return comp_of(o)->scrollMin;
      if (sw_class_is(o, "javax/swing/JSlider") || sw_class_is(o, "javax/swing/JProgressBar")) return sw_of(o)->min;
      return call_cb(o, "javax/swing/BoundedRangeModel", "getMinimum", "()I", NULL, 0, NULL);
    case SWING_BoundedRangeModel_setMinimum:
      if (sw_class_is(o, "javax/swing/JScrollBar")) { comp_of(o)->scrollMin = (int32_t)a0; return 0; }
      if (sw_class_is(o, "javax/swing/JSlider") || sw_class_is(o, "javax/swing/JProgressBar")) { sw_of(o)->min = (int32_t)a0; return 0; }
      call_cb(o, "javax/swing/BoundedRangeModel", "setMinimum", "(I)V", &a0, 1, NULL); return 0;
    case SWING_BoundedRangeModel_getMaximum:
      if (sw_class_is(o, "javax/swing/JScrollBar")) return comp_of(o)->scrollMax;
      if (sw_class_is(o, "javax/swing/JSlider") || sw_class_is(o, "javax/swing/JProgressBar")) return sw_of(o)->max;
      return call_cb(o, "javax/swing/BoundedRangeModel", "getMaximum", "()I", NULL, 0, NULL);
    case SWING_BoundedRangeModel_setMaximum:
      if (sw_class_is(o, "javax/swing/JScrollBar")) { comp_of(o)->scrollMax = (int32_t)a0; return 0; }
      if (sw_class_is(o, "javax/swing/JSlider") || sw_class_is(o, "javax/swing/JProgressBar")) { sw_of(o)->max = (int32_t)a0; return 0; }
      call_cb(o, "javax/swing/BoundedRangeModel", "setMaximum", "(I)V", &a0, 1, NULL); return 0;
    case SWING_BoundedRangeModel_getValue:
      if (sw_class_is(o, "javax/swing/JScrollBar")) return comp_of(o)->scrollValue;
      if (sw_class_is(o, "javax/swing/JSlider") || sw_class_is(o, "javax/swing/JProgressBar")) return sw_of(o)->value;
      return call_cb(o, "javax/swing/BoundedRangeModel", "getValue", "()I", NULL, 0, NULL);
    case SWING_BoundedRangeModel_setValue:
      if (sw_class_is(o, "javax/swing/JScrollBar")) { comp_of(o)->scrollValue = (int32_t)a0; sw_fire_adjust(o, 5); return 0; }
      if (sw_class_is(o, "javax/swing/JSlider") || sw_class_is(o, "javax/swing/JProgressBar")) {
        swing_extra *s = sw_of(o); int32_t v = (int32_t)a0;
        if (v < s->min) v = s->min; if (v > s->max) v = s->max;
        if (s->value != v) { s->value = v; sw_fire_change(o); }
        return 0;
      }
      call_cb(o, "javax/swing/BoundedRangeModel", "setValue", "(I)V", &a0, 1, NULL); return 0;
    case SWING_BoundedRangeModel_getExtent:
      if (sw_class_is(o, "javax/swing/JScrollBar")) return comp_of(o)->scrollVisible;
      return call_cb(o, "javax/swing/BoundedRangeModel", "getExtent", "()I", NULL, 0, NULL);
    case SWING_BoundedRangeModel_setExtent:
      if (sw_class_is(o, "javax/swing/JScrollBar")) { comp_of(o)->scrollVisible = (int32_t)a0; return 0; }
      call_cb(o, "javax/swing/BoundedRangeModel", "setExtent", "(I)V", &a0, 1, NULL); return 0;
    case SWING_BoundedRangeModel_getValueIsAdjusting: return 0;
    case SWING_BoundedRangeModel_setValueIsAdjusting: return 0;
    case SWING_BoundedRangeModel_addChangeListener: comp_add_listener(o, "javax/swing/event/ChangeListener", a0); return 0;
    case SWING_BoundedRangeModel_removeChangeListener: comp_remove_listener(o, "javax/swing/event/ChangeListener", a0); return 0;

    case SWING_ListSelectionModel_setSelectionInterval:
    case SWING_ListSelectionModel_addSelectionInterval:
    case SWING_ListSelectionModel_removeSelectionInterval:
      if (sw_class_is(o, "javax/swing/JList")) {
        if (op == SWING_ListSelectionModel_setSelectionInterval) {
          sw_list_clear_selection(o); comp_of(o)->selectedIndex = (int32_t)a0;
          if (a0 >= 0) comp_of(o)->selected = sw_list_at(o, (int32_t)a0);
        } else if (op == SWING_ListSelectionModel_addSelectionInterval) {
          swing_extra *s = sw_of(o);
          if (!s->selectedIndices) s->selectedIndices = new_list();
          for (int32_t i = (int32_t)a0; i <= (int32_t)a1; i++) jc_list_add(s->selectedIndices, boxi(i));
        } else {
          sw_list_clear_selection(o);
        }
        sw_fire_selection(o, (int32_t)a0, (int32_t)a1, 0);
        return 0;
      }
      call_cb(o, "javax/swing/ListSelectionModel", "setSelectionInterval", "(II)V", (int64_t[]){a0,a1}, 2, NULL);
      return 0;
    case SWING_ListSelectionModel_getMinSelectionIndex:
      if (sw_class_is(o, "javax/swing/JList")) return comp_of(o)->selectedIndex;
      if (sw_class_is(o, "javax/swing/JTable")) return sw_of(o)->selectedRow;
      return call_cb(o, "javax/swing/ListSelectionModel", "getMinSelectionIndex", "()I", NULL, 0, NULL);
    case SWING_ListSelectionModel_getMaxSelectionIndex:
      if (sw_class_is(o, "javax/swing/JList")) return comp_of(o)->selectedIndex;
      if (sw_class_is(o, "javax/swing/JTable")) return sw_of(o)->selectedRow;
      return call_cb(o, "javax/swing/ListSelectionModel", "getMaxSelectionIndex", "()I", NULL, 0, NULL);
    case SWING_ListSelectionModel_isSelectedIndex:
      if (sw_class_is(o, "javax/swing/JList")) return sw_list_is_selected(o, (int32_t)a0);
      if (sw_class_is(o, "javax/swing/JTable")) return sw_of(o)->selectedRow == (int32_t)a0;
      return call_cb(o, "javax/swing/ListSelectionModel", "isSelectedIndex", "(I)Z", &a0, 1, NULL);
    case SWING_ListSelectionModel_getAnchorSelectionIndex:
    case SWING_ListSelectionModel_getLeadSelectionIndex:
      return sw_class_is(o, "javax/swing/JList") ? comp_of(o)->selectedIndex : 0;
    case SWING_ListSelectionModel_setAnchorSelectionIndex:
    case SWING_ListSelectionModel_setLeadSelectionIndex: return 0;
    case SWING_ListSelectionModel_clearSelection:
      if (sw_class_is(o, "javax/swing/JList")) { sw_list_clear_selection(o); return 0; }
      if (sw_class_is(o, "javax/swing/JTable")) { sw_of(o)->selectedRow = -1; return 0; }
      call_cb(o, "javax/swing/ListSelectionModel", "clearSelection", "()V", NULL, 0, NULL); return 0;
    case SWING_ListSelectionModel_isSelectionEmpty:
      if (sw_class_is(o, "javax/swing/JList")) return comp_of(o)->selectedIndex < 0;
      if (sw_class_is(o, "javax/swing/JTable")) return sw_of(o)->selectedRow < 0;
      return call_cb(o, "javax/swing/ListSelectionModel", "isSelectionEmpty", "()Z", NULL, 0, NULL);
    case SWING_ListSelectionModel_insertIndexInterval:
    case SWING_ListSelectionModel_removeIndexInterval:
    case SWING_ListSelectionModel_setValueIsAdjusting: return 0;
    case SWING_ListSelectionModel_getValueIsAdjusting: return 0;
    case SWING_ListSelectionModel_setSelectionMode:
      if (sw_class_is(o, "javax/swing/JList")) { sw_of(o)->selectionMode = (int32_t)a0; return 0; }
      call_cb(o, "javax/swing/ListSelectionModel", "setSelectionMode", "(I)V", &a0, 1, NULL); return 0;
    case SWING_ListSelectionModel_getSelectionMode:
      if (sw_class_is(o, "javax/swing/JList")) return sw_of(o)->selectionMode;
      return call_cb(o, "javax/swing/ListSelectionModel", "getSelectionMode", "()I", NULL, 0, NULL);
    case SWING_ListSelectionModel_addListSelectionListener:
      comp_add_listener(o, "javax/swing/event/ListSelectionListener", a0); return 0;
    case SWING_ListSelectionModel_removeListSelectionListener:
      comp_remove_listener(o, "javax/swing/event/ListSelectionListener", a0); return 0;

    case SWING_TableModel_getRowCount: return sw_table_rows(o);
    case SWING_TableModel_getColumnCount: return sw_table_cols(o);
    case SWING_TableModel_getColumnName: return sw_table_colname(o, (int32_t)a0);
    case SWING_TableModel_getValueAt: return sw_table_value(o, (int32_t)a0, (int32_t)a1);
    case SWING_TableModel_setValueAt: sw_table_set(o, (int32_t)a1, (int32_t)a2, a0); return 0;
    case SWING_TableModel_isCellEditable:
      if (sw_class_is(o, "javax/swing/table/DefaultTableModel")) return 1;
      return call_cb(o, "javax/swing/table/TableModel", "isCellEditable", "(II)Z", (int64_t[]){a0,a1}, 2, NULL);
    case SWING_TableModel_addTableModelListener:
    case SWING_TableModel_removeTableModelListener: return 0;

    case SWING_JOptionPane_init:
      sw_init_jc(o, 0, 1);
      comp_of(o)->opaque = 0;
      return 0;
    case SWING_JOptionPane_showMessageDialog:
    case SWING_JOptionPane_showMessageDialog_2: return 0;
    case SWING_JOptionPane_showConfirmDialog:
    case SWING_JOptionPane_showConfirmDialog_2: return 0;
    case SWING_JOptionPane_showInputDialog:
    case SWING_JOptionPane_showInputDialog_2: return S("");
    case SWING_JOptionPane_getMessage: return sw_of(o)->props;
    case SWING_JOptionPane_setMessage: sw_of(o)->props = a0; return 0;
    default:
      return 0;
  }
}

/* Weak hook used by AWT event dispatch when a listener is a builtin
 * AbstractAction (its actionPerformed is implemented via Swing intrinsics). */
static int swing_action_listener_call(int64_t target, int64_t ev) {
  if (!target) return 0;
  sw_action_obj *a = sw_action_of(target);
  if (!a || !a->listeners) return 1;
  for (int32_t i = 0; i < jc_list_size(a->listeners); i++) {
    int64_t l = jc_list_get(a->listeners, i);
    call_cb(l, "java/awt/event/ActionListener", "actionPerformed",
            "(Ljava/awt/event/ActionEvent;)V", &ev, 1, NULL);
  }
  return 1;
}
