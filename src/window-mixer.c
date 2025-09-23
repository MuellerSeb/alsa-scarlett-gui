// SPDX-FileCopyrightText: 2022-2025 Geoffrey D. Bennett <g@b4.vu>
// SPDX-License-Identifier: GPL-3.0-or-later

#include <gtk/gtk.h>
#include <math.h>

#include "gtkdial.h"
#include "gtkhelper.h"
#include "db.h"
#include "stringhelper.h"
#include "widget-gain.h"
#include "window-mixer.h"

#define STACK_PAGE_SPLIT        "split"
#define STACK_PAGE_COMBINED     "combined"
#define STACK_PAGE_INPUT_LEFT   "input-left"
#define STACK_PAGE_INPUT_RIGHT  "input-right"
#define STACK_PAGE_STEREO_MAIN  "stereo"
#define STACK_PAGE_STEREO_EMPTY "stereo-empty"
#define MIXER_PAN_RANGE         100.0

struct mixer_state;
struct mixer_pair;
struct mixer_input_pair;
struct mixer_input_cell;
struct mixer_stereo_block;

struct mixer_combined_cell {
  struct mixer_pair *pair;
  struct alsa_elem  *left_elem;
  struct alsa_elem  *right_elem;
  GtkStack          *left_stack;
  GtkStack          *right_stack;
  GtkWidget         *left_widget;
  GtkWidget         *right_widget;
  GtkWidget         *combined_box;
  GtkWidget         *volume_box;
  GtkWidget         *volume_dial;
  GtkWidget         *volume_label;
  GtkWidget         *pan_box;
  GtkWidget         *pan_scale;
  GtkWidget         *pan_label;
  GtkWidget         *pan_placeholder;
  int                min_val;
  int                max_val;
  int                min_cdB;
  int                max_cdB;
  int                min_db;
  int                max_db;
  int                zero_is_off;
  int                zero_db_value;
  double             scale;
  double             volume_norm;
  double             pan_norm;
  double             stored_pan_norm;
  gboolean           has_combined;
  gboolean           updating;
  gboolean           is_linear;
  gboolean           stored_pan_valid;
};

struct mixer_pair {
  struct mixer_state        *state;
  int                        pair_index;
  int                        left_mix;
  int                        right_mix;
  GtkWidget                 *toggle_box;
  GtkSwitch                 *toggle_switch;
  GtkWidget                 *toggle_label;
  gboolean                   combined;
  struct mixer_combined_cell *cells;
};

struct mixer_input_cell {
  struct mixer_input_pair *pair;
  struct alsa_elem        *left_elem;
  struct alsa_elem        *right_elem;
  GtkStack                *left_stack;
  GtkStack                *right_stack;
  GtkWidget               *left_widget;
  GtkWidget               *right_widget;
  GtkWidget               *combined_box;
  GtkWidget               *volume_box;
  GtkWidget               *volume_dial;
  GtkWidget               *volume_label;
  GtkWidget               *pan_box;
  GtkWidget               *pan_scale;
  GtkWidget               *pan_label;
  GtkWidget               *pan_placeholder;
  int                      min_val;
  int                      max_val;
  int                      min_cdB;
  int                      max_cdB;
  int                      min_db;
  int                      max_db;
  int                      zero_is_off;
  int                      zero_db_value;
  double                   scale;
  double                   volume_norm;
  double                   pan_norm;
  double                   stored_pan_norm;
  gboolean                 has_combined;
  gboolean                 updating;
  gboolean                 is_linear;
  gboolean                 stored_pan_valid;
};

struct mixer_input_pair {
  struct mixer_state      *state;
  int                      pair_index;
  int                      left_input;
  int                      right_input;
  GtkWidget               *toggle_box;
  GtkSwitch               *toggle_switch;
  GtkWidget               *toggle_label;
  gboolean                 combined;
  struct mixer_input_cell *cells;
};

struct mixer_stereo_block {
  struct mixer_state       *state;
  struct mixer_pair        *mix_pair;
  struct mixer_input_pair  *input_pair;
  GtkStack                 *top_left_stack;
  GtkStack                 *top_right_stack;
  GtkStack                 *bottom_left_stack;
  GtkStack                 *bottom_right_stack;
  GtkWidget                *top_left_widget;
  GtkWidget                *top_right_placeholder;
  GtkWidget                *bottom_left_placeholder;
  GtkWidget                *bottom_right_placeholder;
  GtkWidget                *volume_box;
  GtkWidget                *volume_dial;
  GtkWidget                *volume_label;
  GtkWidget                *pan_box;
  GtkWidget                *pan_scale;
  GtkWidget                *pan_label;
  struct alsa_elem         *elem[2][2];
  int                       min_val;
  int                       max_val;
  int                       min_cdB;
  int                       max_cdB;
  int                       min_db;
  int                       max_db;
  int                       zero_is_off;
  int                       zero_db_value;
  double                    scale;
  double                    volume_norm;
  double                    pan_norm;
  double                    stored_pan_norm;
  gboolean                  has_widget;
  gboolean                  updating;
  gboolean                  is_linear;
  gboolean                  stored_pan_valid;
  gboolean                  active;
  int                       saved_cross_left;
  int                       saved_cross_right;
};

struct mixer_state {
  struct alsa_card   *card;
  GtkWidget          *top;
  GtkWidget          *mixer_top;
  int                 mix_count;
  int                 input_count;
  int                 pair_count;
  int                 input_pair_count;
  int                 stereo_block_count;
  GtkWidget         **mix_labels_left;
  GtkWidget         **mix_labels_right;
  GtkWidget        ***stacks;
  GtkWidget        ***gain_widgets;
  struct alsa_elem ***elems;
  struct mixer_pair   *pairs;
  struct mixer_input_pair *input_pairs;
  struct mixer_pair      **mix_pair_lookup;
  struct mixer_input_pair **input_pair_lookup;
  struct mixer_stereo_block *stereo_blocks;
};

static void mixer_state_free(gpointer data) {
  struct mixer_state *state = data;

  if (!state)
    return;

  if (state->pairs) {
    for (int i = 0; i < state->pair_count; i++)
      g_free(state->pairs[i].cells);
    g_free(state->pairs);
  }

  if (state->input_pairs) {
    for (int i = 0; i < state->input_pair_count; i++)
      g_free(state->input_pairs[i].cells);
    g_free(state->input_pairs);
  }

  g_free(state->mix_pair_lookup);
  g_free(state->input_pair_lookup);
  g_free(state->stereo_blocks);

  if (state->stacks) {
    for (int i = 0; i < state->mix_count; i++)
      g_free(state->stacks[i]);
    g_free(state->stacks);
  }

  if (state->gain_widgets) {
    for (int i = 0; i < state->mix_count; i++)
      g_free(state->gain_widgets[i]);
    g_free(state->gain_widgets);
  }

  if (state->elems) {
    for (int i = 0; i < state->mix_count; i++)
      g_free(state->elems[i]);
    g_free(state->elems);
  }

  g_free(state->mix_labels_left);
  g_free(state->mix_labels_right);
  g_free(state);
}

static void mixer_pair_set_combined(struct mixer_pair *pair, gboolean combined);
static void mixer_combined_sync(struct mixer_combined_cell *cell);
static void mixer_input_pair_set_combined(
  struct mixer_input_pair *pair,
  gboolean                 combined
);
static void mixer_input_sync(struct mixer_input_cell *cell);
static void mixer_state_update_all_pages(struct mixer_state *state);
static void mixer_state_update_stereo_blocks(struct mixer_state *state);

static void mixer_gain_enter(
  GtkEventControllerMotion *controller,
  double x, double y,
  gpointer user_data
) {
  GtkWidget *widget = GTK_WIDGET(user_data);
  GtkWidget *mix_left = g_object_get_data(G_OBJECT(widget), "mix_label_left");
  GtkWidget *mix_right = g_object_get_data(G_OBJECT(widget), "mix_label_right");
  GtkWidget *source_top = g_object_get_data(G_OBJECT(widget), "source_label_top");
  GtkWidget *source_bottom = g_object_get_data(G_OBJECT(widget), "source_label_bottom");

  if (mix_left)
    gtk_widget_add_css_class(mix_left, "mixer-label-hover");
  if (mix_right)
    gtk_widget_add_css_class(mix_right, "mixer-label-hover");
  if (source_top)
    gtk_widget_add_css_class(source_top, "mixer-label-hover");
  if (source_bottom)
    gtk_widget_add_css_class(source_bottom, "mixer-label-hover");
}

static void mixer_gain_leave(
  GtkEventControllerMotion *controller,
  gpointer user_data
) {
  GtkWidget *widget = GTK_WIDGET(user_data);
  GtkWidget *mix_left = g_object_get_data(G_OBJECT(widget), "mix_label_left");
  GtkWidget *mix_right = g_object_get_data(G_OBJECT(widget), "mix_label_right");
  GtkWidget *source_top = g_object_get_data(G_OBJECT(widget), "source_label_top");
  GtkWidget *source_bottom = g_object_get_data(G_OBJECT(widget), "source_label_bottom");

  if (mix_left)
    gtk_widget_remove_css_class(mix_left, "mixer-label-hover");
  if (mix_right)
    gtk_widget_remove_css_class(mix_right, "mixer-label-hover");
  if (source_top)
    gtk_widget_remove_css_class(source_top, "mixer-label-hover");
  if (source_bottom)
    gtk_widget_remove_css_class(source_bottom, "mixer-label-hover");
}

static void add_mixer_hover_controller(GtkWidget *widget) {
  GtkEventController *motion = gtk_event_controller_motion_new();
  g_signal_connect(motion, "enter", G_CALLBACK(mixer_gain_enter), widget);
  g_signal_connect(motion, "leave", G_CALLBACK(mixer_gain_leave), widget);
  gtk_widget_add_controller(widget, motion);
}

static double mixer_value_to_norm(const struct mixer_combined_cell *cell, int value) {
  if (cell->max_val == cell->min_val)
    return 0.0;

  double norm =
    (double)(value - cell->min_val) /
    (double)(cell->max_val - cell->min_val);

  if (norm < 0.0)
    norm = 0.0;
  else if (norm > 1.0)
    norm = 1.0;

  return norm;
}

static int mixer_norm_to_value(const struct mixer_combined_cell *cell, double norm) {
  if (norm < 0.0)
    norm = 0.0;
  else if (norm > 1.0)
    norm = 1.0;

  double value =
    norm * (double)(cell->max_val - cell->min_val) + cell->min_val;

  int result = (int)round(value);

  if (result < cell->min_val)
    result = cell->min_val;
  else if (result > cell->max_val)
    result = cell->max_val;

  return result;
}

static void mixer_combined_update_volume_label(
  struct mixer_combined_cell *cell,
  int                         alsa_value
) {
  if (!cell->volume_label)
    return;

  char s[20];
  char *p = s;
  double value;

  if (cell->is_linear) {
    value = linear_value_to_db(
      alsa_value,
      cell->min_val,
      cell->max_val,
      cell->min_db,
      cell->max_db
    );
  } else {
    value =
      ((double)(alsa_value - cell->min_val)) * cell->scale +
      ((double)cell->min_cdB / 100.0);

    if (value > cell->max_db)
      value = cell->max_db;
    else if (value < cell->min_db)
      value = cell->min_db;
  }

  if (cell->zero_is_off && fabs(value - cell->min_db) < 0.0001) {
    p += sprintf(p, "−∞");
  } else {
    if (cell->scale <= 0.5)
      value = round(value * 10) / 10;

    if (value < 0)
      p += sprintf(p, "−");
    else if (value > 0)
      p += sprintf(p, "+");

    if (cell->scale <= 0.5)
      p += snprintf(p, sizeof(s) - (p - s), "%.1f", fabs(value));
    else
      p += snprintf(p, sizeof(s) - (p - s), "%.0f", fabs(value));

    if (cell->scale > 0.5)
      p += sprintf(p, "dB");
  }

  gtk_label_set_text(GTK_LABEL(cell->volume_label), s);
}

static void mixer_combined_update_pan_label(struct mixer_combined_cell *cell) {
  if (!cell->pan_label)
    return;

  char s[20];
  double pan = cell->pan_norm;

  if (fabs(pan) < 0.01) {
    strcpy(s, "C");
  } else if (pan < 0) {
    int percent = (int)round(fabs(pan) * 100.0);
    snprintf(s, sizeof(s), "L%d", percent);
  } else {
    int percent = (int)round(pan * 100.0);
    snprintf(s, sizeof(s), "R%d", percent);
  }

  gtk_label_set_text(GTK_LABEL(cell->pan_label), s);
}

static void mixer_combined_sync(struct mixer_combined_cell *cell) {
  if (!cell->left_elem || !cell->right_elem)
    return;

  int left_value = alsa_get_elem_value(cell->left_elem);
  int right_value = alsa_get_elem_value(cell->right_elem);

  double left_norm = mixer_value_to_norm(cell, left_value);
  double right_norm = mixer_value_to_norm(cell, right_value);
  double volume_norm = MAX(left_norm, right_norm);

  gboolean have_pan_ratio = volume_norm >= 0.0001;

  if (!have_pan_ratio) {
    volume_norm = 0.0;
    if (cell->stored_pan_valid)
      cell->pan_norm = cell->stored_pan_norm;
    else
      cell->pan_norm = 0.0;
  } else {
    double pan = (right_norm - left_norm) / volume_norm;
    if (pan < -1.0)
      pan = -1.0;
    else if (pan > 1.0)
      pan = 1.0;
    cell->pan_norm = pan;
    cell->stored_pan_norm = pan;
    cell->stored_pan_valid = TRUE;
  }

  cell->volume_norm = volume_norm;

  if (cell->volume_dial) {
    cell->updating = TRUE;
    double volume_value =
      cell->min_val + volume_norm * (cell->max_val - cell->min_val);
    gtk_dial_set_value(GTK_DIAL(cell->volume_dial), volume_value);
    mixer_combined_update_volume_label(cell, (int)round(volume_value));
    cell->updating = FALSE;
  }

  if (cell->pan_scale) {
    cell->updating = TRUE;
    gtk_range_set_value(
      GTK_RANGE(cell->pan_scale),
      cell->pan_norm * MIXER_PAN_RANGE
    );
    mixer_combined_update_pan_label(cell);
    cell->updating = FALSE;
  }
}

static void mixer_combined_elem_updated(
  struct alsa_elem        *elem,
  void                    *user_data
) {
  struct mixer_combined_cell *cell = user_data;

  if (!cell->has_combined || cell->updating)
    return;

  mixer_combined_sync(cell);
}

static void mixer_combined_volume_changed(
  GtkWidget *widget,
  gpointer   user_data
) {
  struct mixer_combined_cell *cell = user_data;

  if (cell->updating)
    return;

  double dial_value = gtk_dial_get_value(GTK_DIAL(cell->volume_dial));
  int alsa_value = (int)round(dial_value);
  double volume_norm = mixer_value_to_norm(cell, alsa_value);

  cell->volume_norm = volume_norm;

  cell->stored_pan_norm = cell->pan_norm;
  cell->stored_pan_valid = TRUE;

  double pan = cell->pan_norm;
  double left_norm = volume_norm;
  double right_norm = volume_norm;

  if (pan > 0)
    left_norm *= 1.0 - pan;
  else if (pan < 0)
    right_norm *= 1.0 + pan;

  int left_value = mixer_norm_to_value(cell, left_norm);
  int right_value = mixer_norm_to_value(cell, right_norm);

  cell->updating = TRUE;
  alsa_set_elem_value(cell->left_elem, left_value);
  alsa_set_elem_value(cell->right_elem, right_value);

  mixer_combined_update_volume_label(cell, alsa_value);
  cell->updating = FALSE;
}

static void mixer_combined_pan_changed(
  GtkWidget *widget,
  gpointer   user_data
) {
  struct mixer_combined_cell *cell = user_data;

  if (cell->updating)
    return;

  if (!cell->pan_scale)
    return;

  double slider_value = gtk_range_get_value(GTK_RANGE(cell->pan_scale));
  double pan_norm = slider_value / MIXER_PAN_RANGE;

  if (pan_norm < -1.0)
    pan_norm = -1.0;
  else if (pan_norm > 1.0)
    pan_norm = 1.0;

  cell->pan_norm = pan_norm;
  cell->stored_pan_norm = cell->pan_norm;
  cell->stored_pan_valid = TRUE;

  double left_norm = cell->volume_norm;
  double right_norm = cell->volume_norm;

  if (pan_norm > 0)
    left_norm *= 1.0 - pan_norm;
  else if (pan_norm < 0)
    right_norm *= 1.0 + pan_norm;

  int left_value = mixer_norm_to_value(cell, left_norm);
  int right_value = mixer_norm_to_value(cell, right_norm);

  cell->updating = TRUE;
  alsa_set_elem_value(cell->left_elem, left_value);
  alsa_set_elem_value(cell->right_elem, right_value);
  mixer_combined_update_pan_label(cell);
  mixer_combined_update_volume_label(
    cell,
    (int)round(gtk_dial_get_value(GTK_DIAL(cell->volume_dial)))
  );
  cell->updating = FALSE;
}

static void mixer_combined_create_widgets(struct mixer_combined_cell *cell) {
  if (!cell->left_stack || !cell->right_stack)
    return;

  cell->min_val = cell->left_elem->min_val;
  cell->max_val = cell->left_elem->max_val;
  cell->min_cdB = cell->left_elem->min_cdB;
  cell->max_cdB = cell->left_elem->max_cdB;
  cell->min_db = round(cell->min_cdB / 100.0);
  cell->max_db = round(cell->max_cdB / 100.0);
  cell->zero_is_off = 1;
  cell->is_linear =
    cell->left_elem->dB_type == SND_CTL_TLVT_DB_LINEAR;

  double step;

  if (cell->is_linear) {
    cell->scale = 0.5;
    step = 0.5;
  } else {
    cell->scale =
      (double)(cell->max_cdB - cell->min_cdB) / 100.0 /
      (cell->max_val - cell->min_val);
    step = 1.0;
  }

  cell->volume_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_hexpand(cell->volume_box, TRUE);
  gtk_widget_set_vexpand(cell->volume_box, TRUE);

  cell->volume_dial = gtk_dial_new_with_range(
    cell->min_val,
    cell->max_val,
    step,
    3 / cell->scale
  );
  gtk_widget_set_vexpand(cell->volume_dial, TRUE);
  gtk_dial_set_is_linear(GTK_DIAL(cell->volume_dial), cell->is_linear);
  gtk_dial_set_taper(GTK_DIAL(cell->volume_dial), GTK_DIAL_TAPER_LOG);

  double zero_db_value;

  if (cell->is_linear) {
    zero_db_value = cdb_to_linear_value(
      0,
      cell->min_val,
      cell->max_val,
      cell->min_cdB,
      cell->max_cdB
    );
  } else {
    zero_db_value =
      (0 - cell->min_cdB) / 100.0 / cell->scale + cell->min_val;
  }

  cell->zero_db_value = (int)round(zero_db_value);

  if (cell->zero_db_value < cell->min_val)
    cell->zero_db_value = cell->min_val;
  else if (cell->zero_db_value > cell->max_val)
    cell->zero_db_value = cell->max_val;

  gtk_dial_set_zero_db(
    GTK_DIAL(cell->volume_dial),
    cell->zero_db_value
  );
  gtk_dial_set_can_control(GTK_DIAL(cell->volume_dial), TRUE);

  cell->volume_label = gtk_label_new(NULL);
  gtk_widget_add_css_class(cell->volume_label, "gain");

  g_signal_connect(
    cell->volume_dial,
    "value-changed",
    G_CALLBACK(mixer_combined_volume_changed),
    cell
  );

  gtk_box_append(GTK_BOX(cell->volume_box), cell->volume_dial);
  gtk_box_append(GTK_BOX(cell->volume_box), cell->volume_label);

  cell->pan_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  gtk_widget_set_hexpand(cell->pan_box, TRUE);
  gtk_widget_set_vexpand(cell->pan_box, FALSE);

  cell->pan_scale = gtk_scale_new_with_range(
    GTK_ORIENTATION_HORIZONTAL,
    -MIXER_PAN_RANGE,
    MIXER_PAN_RANGE,
    1.0
  );
  gtk_range_set_increments(
    GTK_RANGE(cell->pan_scale),
    1.0,
    MIXER_PAN_RANGE / 5.0
  );
  gtk_scale_set_draw_value(GTK_SCALE(cell->pan_scale), FALSE);
  gtk_widget_set_hexpand(cell->pan_scale, TRUE);

  cell->pan_label = gtk_label_new(NULL);
  gtk_widget_add_css_class(cell->pan_label, "gain");

  g_signal_connect(
    cell->pan_scale,
    "value-changed",
    G_CALLBACK(mixer_combined_pan_changed),
    cell
  );

  gtk_box_append(GTK_BOX(cell->pan_box), cell->pan_scale);
  gtk_box_append(GTK_BOX(cell->pan_box), cell->pan_label);

  cell->combined_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  gtk_widget_set_hexpand(cell->combined_box, TRUE);
  gtk_widget_set_vexpand(cell->combined_box, TRUE);
  gtk_box_append(GTK_BOX(cell->combined_box), cell->pan_box);
  gtk_box_append(GTK_BOX(cell->combined_box), cell->volume_box);

  gtk_stack_add_named(cell->left_stack, cell->combined_box, STACK_PAGE_COMBINED);

  cell->pan_placeholder = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_hexpand(cell->pan_placeholder, TRUE);
  gtk_widget_set_vexpand(cell->pan_placeholder, FALSE);
  gtk_stack_add_named(
    cell->right_stack,
    cell->pan_placeholder,
    STACK_PAGE_COMBINED
  );

  GtkWidget *mix_label_left = g_object_get_data(
    G_OBJECT(cell->left_widget),
    "mix_label_left"
  );
  GtkWidget *mix_label_right = g_object_get_data(
    G_OBJECT(cell->left_widget),
    "mix_label_right"
  );
  GtkWidget *source_label_top = g_object_get_data(
    G_OBJECT(cell->left_widget),
    "source_label_top"
  );
  GtkWidget *source_label_bottom = g_object_get_data(
    G_OBJECT(cell->left_widget),
    "source_label_bottom"
  );

  if (cell->volume_box) {
    g_object_set_data(
      G_OBJECT(cell->volume_box),
      "mix_label_left",
      mix_label_left
    );
    g_object_set_data(
      G_OBJECT(cell->volume_box),
      "mix_label_right",
      mix_label_right
    );
    g_object_set_data(
      G_OBJECT(cell->volume_box),
      "source_label_top",
      source_label_top
    );
    g_object_set_data(
      G_OBJECT(cell->volume_box),
      "source_label_bottom",
      source_label_bottom
    );
    add_mixer_hover_controller(cell->volume_box);
  }

  if (cell->pan_box) {
    g_object_set_data(
      G_OBJECT(cell->pan_box),
      "mix_label_left",
      mix_label_left
    );
    g_object_set_data(
      G_OBJECT(cell->pan_box),
      "mix_label_right",
      mix_label_right
    );
    g_object_set_data(
      G_OBJECT(cell->pan_box),
      "source_label_top",
      source_label_top
    );
    g_object_set_data(
      G_OBJECT(cell->pan_box),
      "source_label_bottom",
      source_label_bottom
    );
    add_mixer_hover_controller(cell->pan_box);
  }

  cell->pan_norm = 0.0;
  cell->stored_pan_norm = 0.0;
  cell->stored_pan_valid = TRUE;

  cell->has_combined = TRUE;
}

static double mixer_input_value_to_norm(
  const struct mixer_input_cell *cell,
  int                             value
) {
  if (cell->max_val == cell->min_val)
    return 0.0;

  double norm =
    (double)(value - cell->min_val) /
    (double)(cell->max_val - cell->min_val);

  if (norm < 0.0)
    norm = 0.0;
  else if (norm > 1.0)
    norm = 1.0;

  return norm;
}

static int mixer_input_norm_to_value(
  const struct mixer_input_cell *cell,
  double                          norm
) {
  if (norm < 0.0)
    norm = 0.0;
  else if (norm > 1.0)
    norm = 1.0;

  double value =
    norm * (double)(cell->max_val - cell->min_val) + cell->min_val;

  int result = (int)round(value);

  if (result < cell->min_val)
    result = cell->min_val;
  else if (result > cell->max_val)
    result = cell->max_val;

  return result;
}

static void mixer_input_update_volume_label(
  struct mixer_input_cell *cell,
  int                      alsa_value
) {
  if (!cell->volume_label)
    return;

  char s[20];
  char *p = s;
  double value;

  if (cell->is_linear) {
    value = linear_value_to_db(
      alsa_value,
      cell->min_val,
      cell->max_val,
      cell->min_db,
      cell->max_db
    );
  } else {
    value =
      ((double)(alsa_value - cell->min_val)) * cell->scale +
      ((double)cell->min_cdB / 100.0);

    if (value > cell->max_db)
      value = cell->max_db;
    else if (value < cell->min_db)
      value = cell->min_db;
  }

  if (cell->zero_is_off && fabs(value - cell->min_db) < 0.0001) {
    p += sprintf(p, "−∞");
  } else {
    if (cell->scale <= 0.5)
      value = round(value * 10) / 10;

    if (value < 0)
      p += sprintf(p, "−");
    else if (value > 0)
      p += sprintf(p, "+");

    if (cell->scale <= 0.5)
      p += snprintf(p, sizeof(s) - (p - s), "%.1f", fabs(value));
    else
      p += snprintf(p, sizeof(s) - (p - s), "%.0f", fabs(value));

    if (cell->scale > 0.5)
      p += sprintf(p, "dB");
  }

  gtk_label_set_text(GTK_LABEL(cell->volume_label), s);
}

static void mixer_input_update_balance_label(struct mixer_input_cell *cell) {
  if (!cell->pan_label)
    return;

  char s[20];
  double pan = cell->pan_norm;

  if (fabs(pan) < 0.01) {
    strcpy(s, "C");
  } else if (pan < 0) {
    int percent = (int)round(fabs(pan) * 100.0);
    snprintf(s, sizeof(s), "L%d", percent);
  } else {
    int percent = (int)round(pan * 100.0);
    snprintf(s, sizeof(s), "R%d", percent);
  }

  gtk_label_set_text(GTK_LABEL(cell->pan_label), s);
}

static void mixer_input_sync(struct mixer_input_cell *cell) {
  if (!cell->left_elem || !cell->right_elem)
    return;

  int left_value = alsa_get_elem_value(cell->left_elem);
  int right_value = alsa_get_elem_value(cell->right_elem);

  double left_norm = mixer_input_value_to_norm(cell, left_value);
  double right_norm = mixer_input_value_to_norm(cell, right_value);
  double volume_norm = MAX(left_norm, right_norm);

  gboolean have_pan_ratio = volume_norm >= 0.0001;

  if (!have_pan_ratio) {
    volume_norm = 0.0;
    if (cell->stored_pan_valid)
      cell->pan_norm = cell->stored_pan_norm;
    else
      cell->pan_norm = 0.0;
  } else {
    double pan = (right_norm - left_norm) / volume_norm;
    if (pan < -1.0)
      pan = -1.0;
    else if (pan > 1.0)
      pan = 1.0;
    cell->pan_norm = pan;
    cell->stored_pan_norm = pan;
    cell->stored_pan_valid = TRUE;
  }

  cell->volume_norm = volume_norm;

  if (cell->volume_dial) {
    cell->updating = TRUE;
    double volume_value =
      cell->min_val + volume_norm * (cell->max_val - cell->min_val);
    gtk_dial_set_value(GTK_DIAL(cell->volume_dial), volume_value);
    mixer_input_update_volume_label(cell, (int)round(volume_value));
    cell->updating = FALSE;
  }

  if (cell->pan_scale) {
    cell->updating = TRUE;
    gtk_range_set_value(
      GTK_RANGE(cell->pan_scale),
      cell->pan_norm * MIXER_PAN_RANGE
    );
    mixer_input_update_balance_label(cell);
    cell->updating = FALSE;
  }
}

static void mixer_input_elem_updated(
  struct alsa_elem *elem,
  void             *user_data
) {
  struct mixer_input_cell *cell = user_data;

  if (!cell->has_combined || cell->updating)
    return;

  mixer_input_sync(cell);
}

static void mixer_input_volume_changed(GtkWidget *widget, gpointer user_data) {
  struct mixer_input_cell *cell = user_data;

  if (cell->updating)
    return;

  double dial_value = gtk_dial_get_value(GTK_DIAL(cell->volume_dial));
  int alsa_value = (int)round(dial_value);
  double volume_norm = mixer_input_value_to_norm(cell, alsa_value);

  cell->volume_norm = volume_norm;

  cell->stored_pan_norm = cell->pan_norm;
  cell->stored_pan_valid = TRUE;

  double pan = cell->pan_norm;
  double left_norm = volume_norm;
  double right_norm = volume_norm;

  if (pan > 0)
    left_norm *= 1.0 - pan;
  else if (pan < 0)
    right_norm *= 1.0 + pan;

  int left_value = mixer_input_norm_to_value(cell, left_norm);
  int right_value = mixer_input_norm_to_value(cell, right_norm);

  cell->updating = TRUE;
  alsa_set_elem_value(cell->left_elem, left_value);
  alsa_set_elem_value(cell->right_elem, right_value);

  mixer_input_update_volume_label(cell, alsa_value);
  cell->updating = FALSE;
}

static void mixer_input_balance_changed(GtkWidget *widget, gpointer user_data) {
  struct mixer_input_cell *cell = user_data;

  if (cell->updating)
    return;

  if (!cell->pan_scale)
    return;

  double slider_value = gtk_range_get_value(GTK_RANGE(cell->pan_scale));
  double pan_norm = slider_value / MIXER_PAN_RANGE;

  if (pan_norm < -1.0)
    pan_norm = -1.0;
  else if (pan_norm > 1.0)
    pan_norm = 1.0;

  cell->pan_norm = pan_norm;
  cell->stored_pan_norm = cell->pan_norm;
  cell->stored_pan_valid = TRUE;

  double left_norm = cell->volume_norm;
  double right_norm = cell->volume_norm;

  if (pan_norm > 0)
    left_norm *= 1.0 - pan_norm;
  else if (pan_norm < 0)
    right_norm *= 1.0 + pan_norm;

  int left_value = mixer_input_norm_to_value(cell, left_norm);
  int right_value = mixer_input_norm_to_value(cell, right_norm);

  cell->updating = TRUE;
  alsa_set_elem_value(cell->left_elem, left_value);
  alsa_set_elem_value(cell->right_elem, right_value);
  mixer_input_update_balance_label(cell);
  mixer_input_update_volume_label(
    cell,
    (int)round(gtk_dial_get_value(GTK_DIAL(cell->volume_dial)))
  );
  cell->updating = FALSE;
}

static void mixer_input_create_widgets(struct mixer_input_cell *cell) {
  if (!cell->left_stack || !cell->right_stack)
    return;

  cell->min_val = cell->left_elem->min_val;
  cell->max_val = cell->left_elem->max_val;
  cell->min_cdB = cell->left_elem->min_cdB;
  cell->max_cdB = cell->left_elem->max_cdB;
  cell->min_db = round(cell->min_cdB / 100.0);
  cell->max_db = round(cell->max_cdB / 100.0);
  cell->zero_is_off = 1;
  cell->is_linear =
    cell->left_elem->dB_type == SND_CTL_TLVT_DB_LINEAR;

  double step;

  if (cell->is_linear) {
    cell->scale = 0.5;
    step = 0.5;
  } else {
    cell->scale =
      (double)(cell->max_cdB - cell->min_cdB) / 100.0 /
      (cell->max_val - cell->min_val);
    step = 1.0;
  }

  cell->volume_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_hexpand(cell->volume_box, TRUE);
  gtk_widget_set_vexpand(cell->volume_box, TRUE);

  cell->volume_dial = gtk_dial_new_with_range(
    cell->min_val,
    cell->max_val,
    step,
    3 / cell->scale
  );
  gtk_widget_set_vexpand(cell->volume_dial, TRUE);
  gtk_dial_set_is_linear(GTK_DIAL(cell->volume_dial), cell->is_linear);
  gtk_dial_set_taper(GTK_DIAL(cell->volume_dial), GTK_DIAL_TAPER_LOG);

  double zero_db_value;

  if (cell->is_linear) {
    zero_db_value = cdb_to_linear_value(
      0,
      cell->min_val,
      cell->max_val,
      cell->min_cdB,
      cell->max_cdB
    );
  } else {
    zero_db_value =
      (0 - cell->min_cdB) / 100.0 / cell->scale + cell->min_val;
  }

  cell->zero_db_value = (int)round(zero_db_value);

  if (cell->zero_db_value < cell->min_val)
    cell->zero_db_value = cell->min_val;
  else if (cell->zero_db_value > cell->max_val)
    cell->zero_db_value = cell->max_val;

  gtk_dial_set_zero_db(
    GTK_DIAL(cell->volume_dial),
    cell->zero_db_value
  );
  gtk_dial_set_can_control(GTK_DIAL(cell->volume_dial), TRUE);

  cell->volume_label = gtk_label_new(NULL);
  gtk_widget_add_css_class(cell->volume_label, "gain");

  g_signal_connect(
    cell->volume_dial,
    "value-changed",
    G_CALLBACK(mixer_input_volume_changed),
    cell
  );

  gtk_box_append(GTK_BOX(cell->volume_box), cell->volume_dial);
  gtk_box_append(GTK_BOX(cell->volume_box), cell->volume_label);

  cell->pan_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  gtk_widget_set_hexpand(cell->pan_box, TRUE);
  gtk_widget_set_vexpand(cell->pan_box, FALSE);

  cell->pan_scale = gtk_scale_new_with_range(
    GTK_ORIENTATION_HORIZONTAL,
    -MIXER_PAN_RANGE,
    MIXER_PAN_RANGE,
    1.0
  );
  gtk_range_set_increments(
    GTK_RANGE(cell->pan_scale),
    1.0,
    MIXER_PAN_RANGE / 5.0
  );
  gtk_scale_set_draw_value(GTK_SCALE(cell->pan_scale), FALSE);
  gtk_widget_set_hexpand(cell->pan_scale, TRUE);

  cell->pan_label = gtk_label_new(NULL);
  gtk_widget_add_css_class(cell->pan_label, "gain");

  g_signal_connect(
    cell->pan_scale,
    "value-changed",
    G_CALLBACK(mixer_input_balance_changed),
    cell
  );

  gtk_box_append(GTK_BOX(cell->pan_box), cell->pan_scale);
  gtk_box_append(GTK_BOX(cell->pan_box), cell->pan_label);

  cell->combined_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  gtk_widget_set_hexpand(cell->combined_box, TRUE);
  gtk_widget_set_vexpand(cell->combined_box, TRUE);
  gtk_box_append(GTK_BOX(cell->combined_box), cell->pan_box);
  gtk_box_append(GTK_BOX(cell->combined_box), cell->volume_box);

  gtk_stack_add_named(cell->left_stack, cell->combined_box, STACK_PAGE_INPUT_LEFT);

  cell->pan_placeholder = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_hexpand(cell->pan_placeholder, TRUE);
  gtk_widget_set_vexpand(cell->pan_placeholder, FALSE);
  gtk_stack_add_named(
    cell->right_stack,
    cell->pan_placeholder,
    STACK_PAGE_INPUT_RIGHT
  );

  GtkWidget *mix_label_left = g_object_get_data(
    G_OBJECT(cell->left_widget),
    "mix_label_left"
  );
  GtkWidget *mix_label_right = g_object_get_data(
    G_OBJECT(cell->left_widget),
    "mix_label_right"
  );
  GtkWidget *source_label_top = g_object_get_data(
    G_OBJECT(cell->left_widget),
    "source_label_top"
  );
  GtkWidget *source_label_bottom = g_object_get_data(
    G_OBJECT(cell->left_widget),
    "source_label_bottom"
  );

  if (cell->volume_box) {
    g_object_set_data(
      G_OBJECT(cell->volume_box),
      "mix_label_left",
      mix_label_left
    );
    g_object_set_data(
      G_OBJECT(cell->volume_box),
      "mix_label_right",
      mix_label_right
    );
    g_object_set_data(
      G_OBJECT(cell->volume_box),
      "source_label_top",
      source_label_top
    );
    g_object_set_data(
      G_OBJECT(cell->volume_box),
      "source_label_bottom",
      source_label_bottom
    );
    add_mixer_hover_controller(cell->volume_box);
  }

  if (cell->pan_box) {
    g_object_set_data(
      G_OBJECT(cell->pan_box),
      "mix_label_left",
      mix_label_left
    );
    g_object_set_data(
      G_OBJECT(cell->pan_box),
      "mix_label_right",
      mix_label_right
    );
    g_object_set_data(
      G_OBJECT(cell->pan_box),
      "source_label_top",
      source_label_top
    );
    g_object_set_data(
      G_OBJECT(cell->pan_box),
      "source_label_bottom",
      source_label_bottom
    );
    add_mixer_hover_controller(cell->pan_box);
  }

  cell->pan_norm = 0.0;
  cell->stored_pan_norm = 0.0;
  cell->stored_pan_valid = TRUE;

  cell->has_combined = TRUE;
}

static void mixer_state_init_combined_cells(struct mixer_state *state) {
  if (!state->pairs)
    return;

  if (!state->stacks || !state->gain_widgets || !state->elems)
    return;

  for (int i = 0; i < state->pair_count; i++) {
    struct mixer_pair *pair = &state->pairs[i];

    pair->state = state;
    pair->pair_index = i;
    pair->left_mix = i * 2;
    pair->right_mix = pair->left_mix + 1;

    g_free(pair->cells);
    pair->cells = NULL;

    if (state->input_count <= 0)
      continue;

    pair->cells = g_new0(struct mixer_combined_cell, state->input_count);
    if (!pair->cells)
      continue;

    for (int j = 0; j < state->input_count; j++) {
      struct mixer_combined_cell *cell = &pair->cells[j];

      cell->pair = pair;
      cell->left_elem = state->elems[pair->left_mix][j];
      cell->right_elem = state->elems[pair->right_mix][j];
      cell->left_stack =
        GTK_STACK(state->stacks[pair->left_mix][j]);
      cell->right_stack =
        GTK_STACK(state->stacks[pair->right_mix][j]);
      cell->left_widget = state->gain_widgets[pair->left_mix][j];
      cell->right_widget = state->gain_widgets[pair->right_mix][j];

      if (!cell->left_elem || !cell->right_elem ||
          !cell->left_stack || !cell->right_stack)
        continue;

      mixer_combined_create_widgets(cell);

      alsa_elem_add_callback(
        cell->left_elem,
        mixer_combined_elem_updated,
        cell
      );
      alsa_elem_add_callback(
        cell->right_elem,
        mixer_combined_elem_updated,
        cell
      );

      mixer_combined_sync(cell);
    }
  }
}

static void mixer_state_init_input_pairs(struct mixer_state *state) {
  if (!state->input_pairs)
    return;

  if (!state->stacks || !state->gain_widgets || !state->elems)
    return;

  for (int i = 0; i < state->input_pair_count; i++) {
    struct mixer_input_pair *pair = &state->input_pairs[i];

    pair->state = state;
    pair->pair_index = i;
    pair->left_input = i * 2;
    pair->right_input = pair->left_input + 1;

    g_free(pair->cells);
    pair->cells = NULL;

    if (state->mix_count <= 0)
      continue;

    pair->cells = g_new0(struct mixer_input_cell, state->mix_count);
    if (!pair->cells)
      continue;

    for (int j = 0; j < state->mix_count; j++) {
      struct mixer_input_cell *cell = &pair->cells[j];

      cell->pair = pair;

      if (pair->left_input >= state->input_count ||
          pair->right_input >= state->input_count)
        continue;

      cell->left_elem = state->elems[j][pair->left_input];
      cell->right_elem = state->elems[j][pair->right_input];
      cell->left_stack =
        GTK_STACK(state->stacks[j][pair->left_input]);
      cell->right_stack =
        GTK_STACK(state->stacks[j][pair->right_input]);
      cell->left_widget = state->gain_widgets[j][pair->left_input];
      cell->right_widget = state->gain_widgets[j][pair->right_input];

      if (!cell->left_elem || !cell->right_elem ||
          !cell->left_stack || !cell->right_stack)
        continue;

      mixer_input_create_widgets(cell);

      alsa_elem_add_callback(
        cell->left_elem,
        mixer_input_elem_updated,
        cell
      );
      alsa_elem_add_callback(
        cell->right_elem,
        mixer_input_elem_updated,
        cell
      );

      mixer_input_sync(cell);
    }
  }
}

static double mixer_stereo_value_to_norm(
  const struct mixer_stereo_block *block,
  int                               value
) {
  if (block->max_val == block->min_val)
    return 0.0;

  double norm =
    (double)(value - block->min_val) /
    (double)(block->max_val - block->min_val);

  if (norm < 0.0)
    norm = 0.0;
  else if (norm > 1.0)
    norm = 1.0;

  return norm;
}

static int mixer_stereo_norm_to_value(
  const struct mixer_stereo_block *block,
  double                             norm
) {
  if (norm < 0.0)
    norm = 0.0;
  else if (norm > 1.0)
    norm = 1.0;

  double value =
    norm * (double)(block->max_val - block->min_val) + block->min_val;

  int result = (int)round(value);

  if (result < block->min_val)
    result = block->min_val;
  else if (result > block->max_val)
    result = block->max_val;

  return result;
}

static void mixer_stereo_update_volume_label(
  struct mixer_stereo_block *block,
  int                        alsa_value
) {
  if (!block->volume_label)
    return;

  char s[20];
  char *p = s;
  double value;

  if (block->is_linear) {
    value = linear_value_to_db(
      alsa_value,
      block->min_val,
      block->max_val,
      block->min_db,
      block->max_db
    );
  } else {
    value =
      ((double)(alsa_value - block->min_val)) * block->scale +
      ((double)block->min_cdB / 100.0);

    if (value > block->max_db)
      value = block->max_db;
    else if (value < block->min_db)
      value = block->min_db;
  }

  if (block->zero_is_off && fabs(value - block->min_db) < 0.0001) {
    p += sprintf(p, "−∞");
  } else {
    if (block->scale <= 0.5)
      value = round(value * 10) / 10;

    if (value < 0)
      p += sprintf(p, "−");
    else if (value > 0)
      p += sprintf(p, "+");

    if (block->scale <= 0.5)
      p += snprintf(p, sizeof(s) - (p - s), "%.1f", fabs(value));
    else
      p += snprintf(p, sizeof(s) - (p - s), "%.0f", fabs(value));

    if (block->scale > 0.5)
      p += sprintf(p, "dB");
  }

  gtk_label_set_text(GTK_LABEL(block->volume_label), s);
}

static void mixer_stereo_update_pan_label(struct mixer_stereo_block *block) {
  if (!block->pan_label)
    return;

  char s[20];
  double pan = block->pan_norm;

  if (fabs(pan) < 0.01) {
    strcpy(s, "C");
  } else if (pan < 0) {
    int percent = (int)round(fabs(pan) * 100.0);
    snprintf(s, sizeof(s), "L%d", percent);
  } else {
    int percent = (int)round(pan * 100.0);
    snprintf(s, sizeof(s), "R%d", percent);
  }

  gtk_label_set_text(GTK_LABEL(block->pan_label), s);
}

static void mixer_stereo_block_sync(struct mixer_stereo_block *block) {
  if (!block->elem[0][0] || !block->elem[1][1])
    return;

  int left_value = alsa_get_elem_value(block->elem[0][0]);
  int right_value = alsa_get_elem_value(block->elem[1][1]);

  double left_norm = mixer_stereo_value_to_norm(block, left_value);
  double right_norm = mixer_stereo_value_to_norm(block, right_value);
  double volume_norm = MAX(left_norm, right_norm);

  gboolean have_pan_ratio = volume_norm >= 0.0001;

  if (!have_pan_ratio) {
    volume_norm = 0.0;
    if (block->stored_pan_valid)
      block->pan_norm = block->stored_pan_norm;
    else
      block->pan_norm = 0.0;
  } else {
    double pan = (right_norm - left_norm) / volume_norm;
    if (pan < -1.0)
      pan = -1.0;
    else if (pan > 1.0)
      pan = 1.0;
    block->pan_norm = pan;
    block->stored_pan_norm = pan;
    block->stored_pan_valid = TRUE;
  }

  block->volume_norm = volume_norm;

  if (block->volume_dial) {
    block->updating = TRUE;
    double volume_value =
      block->min_val + volume_norm * (block->max_val - block->min_val);
    gtk_dial_set_value(GTK_DIAL(block->volume_dial), volume_value);
    mixer_stereo_update_volume_label(block, (int)round(volume_value));
    block->updating = FALSE;
  }

  if (block->pan_scale) {
    block->updating = TRUE;
    gtk_range_set_value(
      GTK_RANGE(block->pan_scale),
      block->pan_norm * MIXER_PAN_RANGE
    );
    mixer_stereo_update_pan_label(block);
    block->updating = FALSE;
  }
}

static void mixer_stereo_block_elem_updated(
  struct alsa_elem *elem,
  void             *user_data
) {
  struct mixer_stereo_block *block = user_data;

  if (!block->has_widget || block->updating)
    return;

  mixer_stereo_block_sync(block);
}

static void mixer_stereo_block_volume_changed(
  GtkWidget *widget,
  gpointer   user_data
) {
  struct mixer_stereo_block *block = user_data;

  if (block->updating)
    return;

  double dial_value = gtk_dial_get_value(GTK_DIAL(block->volume_dial));
  int alsa_value = (int)round(dial_value);
  double volume_norm = mixer_stereo_value_to_norm(block, alsa_value);

  block->volume_norm = volume_norm;

  block->stored_pan_norm = block->pan_norm;
  block->stored_pan_valid = TRUE;

  double pan = block->pan_norm;
  double left_norm = volume_norm;
  double right_norm = volume_norm;

  if (pan > 0)
    left_norm *= 1.0 - pan;
  else if (pan < 0)
    right_norm *= 1.0 + pan;

  int left_value = mixer_stereo_norm_to_value(block, left_norm);
  int right_value = mixer_stereo_norm_to_value(block, right_norm);

  block->updating = TRUE;
  alsa_set_elem_value(block->elem[0][0], left_value);
  alsa_set_elem_value(block->elem[1][1], right_value);

  if (block->elem[0][1])
    alsa_set_elem_value(block->elem[0][1], block->min_val);
  if (block->elem[1][0])
    alsa_set_elem_value(block->elem[1][0], block->min_val);

  mixer_stereo_update_volume_label(block, alsa_value);
  block->updating = FALSE;
}

static void mixer_stereo_block_pan_changed(
  GtkWidget *widget,
  gpointer   user_data
) {
  struct mixer_stereo_block *block = user_data;

  if (block->updating)
    return;

  if (!block->pan_scale)
    return;

  double slider_value = gtk_range_get_value(GTK_RANGE(block->pan_scale));
  double pan_norm = slider_value / MIXER_PAN_RANGE;

  if (pan_norm < -1.0)
    pan_norm = -1.0;
  else if (pan_norm > 1.0)
    pan_norm = 1.0;

  block->pan_norm = pan_norm;
  block->stored_pan_norm = block->pan_norm;
  block->stored_pan_valid = TRUE;

  double left_norm = block->volume_norm;
  double right_norm = block->volume_norm;

  if (pan_norm > 0)
    left_norm *= 1.0 - pan_norm;
  else if (pan_norm < 0)
    right_norm *= 1.0 + pan_norm;

  int left_value = mixer_stereo_norm_to_value(block, left_norm);
  int right_value = mixer_stereo_norm_to_value(block, right_norm);

  block->updating = TRUE;
  alsa_set_elem_value(block->elem[0][0], left_value);
  alsa_set_elem_value(block->elem[1][1], right_value);
  if (block->elem[0][1])
    alsa_set_elem_value(block->elem[0][1], block->min_val);
  if (block->elem[1][0])
    alsa_set_elem_value(block->elem[1][0], block->min_val);
  mixer_stereo_update_pan_label(block);
  mixer_stereo_update_volume_label(
    block,
    (int)round(gtk_dial_get_value(GTK_DIAL(block->volume_dial)))
  );
  block->updating = FALSE;
}

static void mixer_stereo_block_create_widgets(struct mixer_stereo_block *block) {
  if (!block->top_left_stack)
    return;

  struct alsa_elem *primary = block->elem[0][0];
  if (!primary)
    return;

  block->min_val = primary->min_val;
  block->max_val = primary->max_val;
  block->min_cdB = primary->min_cdB;
  block->max_cdB = primary->max_cdB;
  block->min_db = round(block->min_cdB / 100.0);
  block->max_db = round(block->max_cdB / 100.0);
  block->zero_is_off = 1;
  block->is_linear =
    primary->dB_type == SND_CTL_TLVT_DB_LINEAR;

  double step;

  if (block->is_linear) {
    block->scale = 0.5;
    step = 0.5;
  } else {
    block->scale =
      (double)(block->max_cdB - block->min_cdB) / 100.0 /
      (block->max_val - block->min_val);
    step = 1.0;
  }

  block->volume_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
  gtk_widget_set_hexpand(block->volume_box, TRUE);
  gtk_widget_set_vexpand(block->volume_box, TRUE);

  block->volume_dial = gtk_dial_new_with_range(
    block->min_val,
    block->max_val,
    step,
    3 / block->scale
  );
  gtk_widget_set_vexpand(block->volume_dial, TRUE);
  gtk_dial_set_is_linear(GTK_DIAL(block->volume_dial), block->is_linear);
  gtk_dial_set_taper(GTK_DIAL(block->volume_dial), GTK_DIAL_TAPER_LOG);

  double zero_db_value;

  if (block->is_linear) {
    zero_db_value = cdb_to_linear_value(
      0,
      block->min_val,
      block->max_val,
      block->min_cdB,
      block->max_cdB
    );
  } else {
    zero_db_value =
      (0 - block->min_cdB) / 100.0 / block->scale + block->min_val;
  }

  block->zero_db_value = (int)round(zero_db_value);

  if (block->zero_db_value < block->min_val)
    block->zero_db_value = block->min_val;
  else if (block->zero_db_value > block->max_val)
    block->zero_db_value = block->max_val;

  gtk_dial_set_zero_db(
    GTK_DIAL(block->volume_dial),
    block->zero_db_value
  );
  gtk_dial_set_can_control(GTK_DIAL(block->volume_dial), TRUE);

  block->volume_label = gtk_label_new(NULL);
  gtk_widget_add_css_class(block->volume_label, "gain");

  g_signal_connect(
    block->volume_dial,
    "value-changed",
    G_CALLBACK(mixer_stereo_block_volume_changed),
    block
  );

  gtk_box_append(GTK_BOX(block->volume_box), block->volume_dial);
  gtk_box_append(GTK_BOX(block->volume_box), block->volume_label);

  block->pan_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  gtk_widget_set_hexpand(block->pan_box, TRUE);
  gtk_widget_set_vexpand(block->pan_box, FALSE);

  block->pan_scale = gtk_scale_new_with_range(
    GTK_ORIENTATION_HORIZONTAL,
    -MIXER_PAN_RANGE,
    MIXER_PAN_RANGE,
    1.0
  );
  gtk_range_set_increments(
    GTK_RANGE(block->pan_scale),
    1.0,
    MIXER_PAN_RANGE / 5.0
  );
  gtk_scale_set_draw_value(GTK_SCALE(block->pan_scale), FALSE);
  gtk_widget_set_hexpand(block->pan_scale, TRUE);

  block->pan_label = gtk_label_new(NULL);
  gtk_widget_add_css_class(block->pan_label, "gain");

  g_signal_connect(
    block->pan_scale,
    "value-changed",
    G_CALLBACK(mixer_stereo_block_pan_changed),
    block
  );

  gtk_box_append(GTK_BOX(block->pan_box), block->pan_scale);
  gtk_box_append(GTK_BOX(block->pan_box), block->pan_label);

  GtkWidget *combined_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
  gtk_widget_set_hexpand(combined_box, TRUE);
  gtk_widget_set_vexpand(combined_box, TRUE);
  gtk_box_append(GTK_BOX(combined_box), block->pan_box);
  gtk_box_append(GTK_BOX(combined_box), block->volume_box);

  gtk_stack_add_named(block->top_left_stack, combined_box, STACK_PAGE_STEREO_MAIN);

  if (block->top_right_stack) {
    block->top_right_placeholder = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(block->top_right_placeholder, TRUE);
    gtk_widget_set_vexpand(block->top_right_placeholder, TRUE);
    gtk_stack_add_named(
      block->top_right_stack,
      block->top_right_placeholder,
      STACK_PAGE_STEREO_EMPTY
    );
  }

  if (block->bottom_left_stack) {
    block->bottom_left_placeholder = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(block->bottom_left_placeholder, TRUE);
    gtk_widget_set_vexpand(block->bottom_left_placeholder, TRUE);
    gtk_stack_add_named(
      block->bottom_left_stack,
      block->bottom_left_placeholder,
      STACK_PAGE_STEREO_EMPTY
    );
  }

  if (block->bottom_right_stack) {
    block->bottom_right_placeholder = gtk_box_new(GTK_ORIENTATION_VERTICAL, 0);
    gtk_widget_set_hexpand(block->bottom_right_placeholder, TRUE);
    gtk_widget_set_vexpand(block->bottom_right_placeholder, TRUE);
    gtk_stack_add_named(
      block->bottom_right_stack,
      block->bottom_right_placeholder,
      STACK_PAGE_STEREO_EMPTY
    );
  }

  GtkWidget *reference_widget = NULL;

  if (block->state && block->mix_pair && block->input_pair) {
    int left_mix = block->mix_pair->left_mix;
    int left_input = block->input_pair->left_input;

    if (block->state->gain_widgets &&
        left_mix >= 0 && left_mix < block->state->mix_count &&
        left_input >= 0 && left_input < block->state->input_count)
      reference_widget = block->state->gain_widgets[left_mix][left_input];
  }

  GtkWidget *mix_label_left = reference_widget ? g_object_get_data(
    G_OBJECT(reference_widget),
    "mix_label_left"
  ) : NULL;

  GtkWidget *mix_label_right = reference_widget ? g_object_get_data(
    G_OBJECT(reference_widget),
    "mix_label_right"
  ) : NULL;

  GtkWidget *source_label_top = reference_widget ? g_object_get_data(
    G_OBJECT(reference_widget),
    "source_label_top"
  ) : NULL;

  GtkWidget *source_label_bottom = reference_widget ? g_object_get_data(
    G_OBJECT(reference_widget),
    "source_label_bottom"
  ) : NULL;

  if (block->volume_box) {
    g_object_set_data(
      G_OBJECT(block->volume_box),
      "mix_label_left",
      mix_label_left
    );
    g_object_set_data(
      G_OBJECT(block->volume_box),
      "mix_label_right",
      mix_label_right
    );
    g_object_set_data(
      G_OBJECT(block->volume_box),
      "source_label_top",
      source_label_top
    );
    g_object_set_data(
      G_OBJECT(block->volume_box),
      "source_label_bottom",
      source_label_bottom
    );
    add_mixer_hover_controller(block->volume_box);
  }

  if (block->pan_box) {
    g_object_set_data(
      G_OBJECT(block->pan_box),
      "mix_label_left",
      mix_label_left
    );
    g_object_set_data(
      G_OBJECT(block->pan_box),
      "mix_label_right",
      mix_label_right
    );
    g_object_set_data(
      G_OBJECT(block->pan_box),
      "source_label_top",
      source_label_top
    );
    g_object_set_data(
      G_OBJECT(block->pan_box),
      "source_label_bottom",
      source_label_bottom
    );
    add_mixer_hover_controller(block->pan_box);
  }

  block->pan_norm = 0.0;
  block->stored_pan_norm = 0.0;
  block->stored_pan_valid = TRUE;

  block->has_widget = TRUE;
}

static void mixer_stereo_block_activate(struct mixer_stereo_block *block) {
  if (block->active)
    return;

  if (block->elem[0][1])
    block->saved_cross_left = alsa_get_elem_value(block->elem[0][1]);
  if (block->elem[1][0])
    block->saved_cross_right = alsa_get_elem_value(block->elem[1][0]);

  block->active = TRUE;

  if (block->elem[0][1])
    alsa_set_elem_value(block->elem[0][1], block->min_val);
  if (block->elem[1][0])
    alsa_set_elem_value(block->elem[1][0], block->min_val);

  mixer_stereo_block_sync(block);
}

static void mixer_stereo_block_deactivate(struct mixer_stereo_block *block) {
  if (!block->active)
    return;

  if (block->elem[0][1])
    alsa_set_elem_value(block->elem[0][1], block->saved_cross_left);
  if (block->elem[1][0])
    alsa_set_elem_value(block->elem[1][0], block->saved_cross_right);

  block->active = FALSE;
  mixer_stereo_block_sync(block);
}

static void mixer_state_init_stereo_blocks(struct mixer_state *state) {
  if (!state->pairs || !state->input_pairs)
    return;

  g_free(state->stereo_blocks);
  state->stereo_blocks = NULL;
  state->stereo_block_count = state->pair_count * state->input_pair_count;

  if (state->stereo_block_count <= 0)
    return;

  state->stereo_blocks = g_new0(
    struct mixer_stereo_block,
    state->stereo_block_count
  );

  if (!state->stereo_blocks)
    return;

  for (int i = 0; i < state->pair_count; i++) {
    struct mixer_pair *mix_pair = &state->pairs[i];

    for (int j = 0; j < state->input_pair_count; j++) {
      struct mixer_input_pair *input_pair = &state->input_pairs[j];
      int index = i * state->input_pair_count + j;
      struct mixer_stereo_block *block = &state->stereo_blocks[index];

      block->state = state;
      block->mix_pair = mix_pair;
      block->input_pair = input_pair;

      if (!state->elems || !state->stacks)
        continue;

      int left_mix = mix_pair->left_mix;
      int right_mix = mix_pair->right_mix;
      int left_input = input_pair->left_input;
      int right_input = input_pair->right_input;

      if (left_mix < 0 || left_mix >= state->mix_count ||
          right_mix < 0 || right_mix >= state->mix_count ||
          left_input < 0 || left_input >= state->input_count ||
          right_input < 0 || right_input >= state->input_count)
        continue;

      block->elem[0][0] = state->elems[left_mix][left_input];
      block->elem[0][1] = state->elems[left_mix][right_input];
      block->elem[1][0] = state->elems[right_mix][left_input];
      block->elem[1][1] = state->elems[right_mix][right_input];

      block->top_left_stack =
        GTK_STACK(state->stacks[left_mix][left_input]);
      block->top_right_stack =
        GTK_STACK(state->stacks[left_mix][right_input]);
      block->bottom_left_stack =
        GTK_STACK(state->stacks[right_mix][left_input]);
      block->bottom_right_stack =
        GTK_STACK(state->stacks[right_mix][right_input]);

      if (!block->elem[0][0] || !block->elem[1][1] ||
          !block->top_left_stack)
        continue;

      mixer_stereo_block_create_widgets(block);

      alsa_elem_add_callback(
        block->elem[0][0],
        mixer_stereo_block_elem_updated,
        block
      );
      if (block->elem[0][1])
        alsa_elem_add_callback(
          block->elem[0][1],
          mixer_stereo_block_elem_updated,
          block
        );
      if (block->elem[1][0])
        alsa_elem_add_callback(
          block->elem[1][0],
          mixer_stereo_block_elem_updated,
          block
        );
      alsa_elem_add_callback(
        block->elem[1][1],
        mixer_stereo_block_elem_updated,
        block
      );

      mixer_stereo_block_sync(block);
    }
  }
}

static void mixer_state_update_stereo_blocks(struct mixer_state *state) {
  if (!state->stereo_blocks)
    return;

  for (int i = 0; i < state->stereo_block_count; i++) {
    struct mixer_stereo_block *block = &state->stereo_blocks[i];

    gboolean should_be_active =
      block->mix_pair && block->input_pair &&
      block->mix_pair->combined && block->input_pair->combined &&
      block->has_widget;

    if (should_be_active)
      mixer_stereo_block_activate(block);
    else
      mixer_stereo_block_deactivate(block);
  }
}

static void mixer_state_update_all_pages(struct mixer_state *state) {
  if (!state->stacks)
    return;

  for (int mix = 0; mix < state->mix_count; mix++) {
    for (int input = 0; input < state->input_count; input++) {
      GtkStack *stack =
        state->stacks[mix] ? GTK_STACK(state->stacks[mix][input]) : NULL;

      if (!stack)
        continue;

      const char *page = STACK_PAGE_SPLIT;

      struct mixer_pair *mix_pair = state->mix_pair_lookup ?
        state->mix_pair_lookup[mix] : NULL;
      struct mixer_input_pair *input_pair = state->input_pair_lookup ?
        state->input_pair_lookup[input] : NULL;

      gboolean mix_combined = mix_pair && mix_pair->combined;
      gboolean input_combined = input_pair && input_pair->combined;
      gboolean mix_is_left = mix_pair && mix == mix_pair->left_mix;
      gboolean mix_is_right = mix_pair && mix == mix_pair->right_mix;
      gboolean input_is_left = input_pair && input == input_pair->left_input;
      gboolean input_is_right = input_pair && input == input_pair->right_input;

      if (mix_combined && input_combined) {
        struct mixer_stereo_block *block = NULL;

        if (state->stereo_blocks && mix_pair && input_pair) {
          int index =
            mix_pair->pair_index * state->input_pair_count +
            input_pair->pair_index;

          if (index >= 0 && index < state->stereo_block_count)
            block = &state->stereo_blocks[index];
        }

        if (block && block->has_widget) {
          if (mix_is_left && input_is_left)
            page = STACK_PAGE_STEREO_MAIN;
          else if ((mix_is_left && input_is_right && block->top_right_stack) ||
                   (mix_is_right && input_is_left && block->bottom_left_stack) ||
                   (mix_is_right && input_is_right && block->bottom_right_stack))
            page = STACK_PAGE_STEREO_EMPTY;
        }

        if (g_strcmp0(page, STACK_PAGE_SPLIT) == 0) {
          if (mix_combined) {
            struct mixer_combined_cell *cell =
              mix_pair && mix_pair->cells ? &mix_pair->cells[input] : NULL;
            if (cell && cell->has_combined)
              page = STACK_PAGE_COMBINED;
          }
          if (g_strcmp0(page, STACK_PAGE_SPLIT) == 0 && input_combined) {
            struct mixer_input_cell *cell =
              input_pair && input_pair->cells ? &input_pair->cells[mix] : NULL;
            if (cell && cell->has_combined)
              page = input_is_left ? STACK_PAGE_INPUT_LEFT : STACK_PAGE_INPUT_RIGHT;
          }
        }
      } else if (mix_combined) {
        struct mixer_combined_cell *cell =
          mix_pair && mix_pair->cells ? &mix_pair->cells[input] : NULL;
        if (cell && cell->has_combined && (mix_is_left || mix_is_right))
          page = STACK_PAGE_COMBINED;
      } else if (input_combined) {
        struct mixer_input_cell *cell =
          input_pair && input_pair->cells ? &input_pair->cells[mix] : NULL;
        if (cell && cell->has_combined)
          page = input_is_left ? STACK_PAGE_INPUT_LEFT : STACK_PAGE_INPUT_RIGHT;
      }

      if (!gtk_stack_get_child_by_name(stack, page))
        page = STACK_PAGE_SPLIT;

      gboolean hide_stack = FALSE;

      if (mix_combined && mix_is_right)
        hide_stack = TRUE;

      if (input_combined && input_is_right)
        hide_stack = TRUE;

      gtk_widget_set_visible(GTK_WIDGET(stack), !hide_stack);
      gtk_stack_set_visible_child_name(stack, page);
    }
  }
}

static void mixer_pair_update_toggle_label(struct mixer_pair *pair) {
  if (!pair->toggle_label)
    return;

  gtk_label_set_text(
    GTK_LABEL(pair->toggle_label),
    pair->combined ? "Stereo" : "Dual"
  );
}

static void mixer_pair_apply_labels(struct mixer_pair *pair) {
  struct mixer_state *state = pair->state;

  if (!state)
    return;

  char label[16];
  GtkWidget *left_mix_left_label =
    (state->mix_labels_left && pair->left_mix < state->mix_count) ?
      state->mix_labels_left[pair->left_mix] : NULL;
  GtkWidget *left_mix_right_label =
    (state->mix_labels_right && pair->left_mix < state->mix_count) ?
      state->mix_labels_right[pair->left_mix] : NULL;
  GtkWidget *right_mix_left_label =
    (state->mix_labels_left && pair->right_mix < state->mix_count) ?
      state->mix_labels_left[pair->right_mix] : NULL;
  GtkWidget *right_mix_right_label =
    (state->mix_labels_right && pair->right_mix < state->mix_count) ?
      state->mix_labels_right[pair->right_mix] : NULL;

  if (pair->combined) {
    gboolean have_stereo_inputs = FALSE;

    if (state->input_pairs) {
      for (int j = 0; j < state->input_pair_count; j++) {
        if (state->input_pairs[j].combined) {
          have_stereo_inputs = TRUE;
          break;
        }
      }
    }

    const char *pan_label_text = have_stereo_inputs ? "Pan/Bal" : "Pan";

    snprintf(
      label,
      sizeof(label),
      "Mix %c/%c",
      'A' + pair->left_mix,
      'A' + pair->right_mix
    );
    if (left_mix_left_label) {
      gtk_label_set_text(GTK_LABEL(left_mix_left_label), label);
      gtk_widget_set_visible(left_mix_left_label, TRUE);
    }
    if (left_mix_right_label) {
      gtk_label_set_text(GTK_LABEL(left_mix_right_label), pan_label_text);
      gtk_widget_set_visible(left_mix_right_label, TRUE);
    }
    if (right_mix_left_label) {
      gtk_label_set_text(GTK_LABEL(right_mix_left_label), "");
      gtk_widget_set_visible(right_mix_left_label, FALSE);
    }
    if (right_mix_right_label) {
      gtk_label_set_text(GTK_LABEL(right_mix_right_label), "");
      gtk_widget_set_visible(right_mix_right_label, FALSE);
    }
  } else {
    snprintf(
      label,
      sizeof(label),
      "Mix %c",
      'A' + pair->left_mix
    );
    if (left_mix_left_label) {
      gtk_label_set_text(GTK_LABEL(left_mix_left_label), label);
      gtk_widget_set_visible(left_mix_left_label, TRUE);
    }
    if (left_mix_right_label) {
      gtk_label_set_text(GTK_LABEL(left_mix_right_label), label);
      gtk_widget_set_visible(left_mix_right_label, TRUE);
    }
    snprintf(
      label,
      sizeof(label),
      "Mix %c",
      'A' + pair->right_mix
    );
    if (right_mix_left_label) {
      gtk_label_set_text(GTK_LABEL(right_mix_left_label), label);
      gtk_widget_set_visible(right_mix_left_label, TRUE);
    }
    if (right_mix_right_label) {
      gtk_label_set_text(GTK_LABEL(right_mix_right_label), label);
      gtk_widget_set_visible(right_mix_right_label, TRUE);
    }
  }
}

static void mixer_state_refresh_pan_labels(struct mixer_state *state) {
  if (!state || !state->pairs)
    return;

  for (int i = 0; i < state->pair_count; i++)
    mixer_pair_apply_labels(&state->pairs[i]);
}

static void mixer_pair_set_combined(struct mixer_pair *pair, gboolean combined) {
  struct mixer_state *state = pair->state;

  if (!state)
    return;

  pair->combined = combined;
  mixer_pair_update_toggle_label(pair);

  if (!pair->cells)
    return;

  mixer_pair_apply_labels(pair);

  for (int i = 0; i < state->input_count; i++) {
    struct mixer_combined_cell *cell = &pair->cells[i];

    if (!cell->has_combined)
      continue;

    mixer_combined_sync(cell);
  }

  mixer_state_update_stereo_blocks(state);
  mixer_state_update_all_pages(state);
}

static void mixer_input_pair_update_toggle_label(struct mixer_input_pair *pair) {
  if (!pair->toggle_label)
    return;

  gtk_label_set_text(
    GTK_LABEL(pair->toggle_label),
    pair->combined ? "Stereo" : "Dual"
  );
}

static struct routing_snk *get_mixer_r_snk(
  struct alsa_card *card,
  int               input_num
);

static void mixer_input_pair_apply_labels(struct mixer_input_pair *pair) {
  struct mixer_state *state = pair->state;

  if (!state || !state->card)
    return;

  struct routing_snk *left = get_mixer_r_snk(
    state->card,
    pair->left_input + 1
  );
  struct routing_snk *right = get_mixer_r_snk(
    state->card,
    pair->right_input + 1
  );

  if (left) {
    if (left->mixer_label_top)
      gtk_widget_set_visible(left->mixer_label_top, TRUE);
    if (left->mixer_label_bottom)
      gtk_widget_set_visible(left->mixer_label_bottom, TRUE);
  }

  gboolean show_right = !pair->combined;

  if (right) {
    if (right->mixer_label_top)
      gtk_widget_set_visible(right->mixer_label_top, show_right);
    if (right->mixer_label_bottom)
      gtk_widget_set_visible(right->mixer_label_bottom, show_right);
  }
}

static void mixer_input_pair_set_combined(
  struct mixer_input_pair *pair,
  gboolean                 combined
) {
  struct mixer_state *state = pair->state;

  if (!state)
    return;

  if (pair->combined == combined)
    return;

  pair->combined = combined;
  mixer_input_pair_update_toggle_label(pair);
  mixer_input_pair_apply_labels(pair);

  if (pair->cells) {
    for (int i = 0; i < state->mix_count; i++) {
      struct mixer_input_cell *cell = &pair->cells[i];

      if (!cell->has_combined)
        continue;

      mixer_input_sync(cell);
    }
  }

  mixer_state_refresh_pan_labels(state);
  mixer_state_update_stereo_blocks(state);
  mixer_state_update_all_pages(state);
}

static void mixer_pair_toggle_notify(
  GtkSwitch *widget,
  GParamSpec *pspec,
  gpointer    user_data
) {
  struct mixer_pair *pair = user_data;

  mixer_pair_set_combined(pair, gtk_switch_get_active(widget));
}

static void mixer_input_pair_toggle_notify(
  GtkSwitch *widget,
  GParamSpec *pspec,
  gpointer    user_data
) {
  struct mixer_input_pair *pair = user_data;

  mixer_input_pair_set_combined(pair, gtk_switch_get_active(widget));
}

static struct routing_snk *get_mixer_r_snk(
  struct alsa_card *card,
  int               input_num
) {
  for (int i = 0; i < card->routing_snks->len; i++) {
    struct routing_snk *r_snk = &g_array_index(
      card->routing_snks, struct routing_snk, i
    );
    struct alsa_elem *elem = r_snk->elem;

    if (elem->port_category != PC_MIX)
      continue;

    if (elem->lr_num == input_num)
      return r_snk;
  }
  return NULL;
}

GtkWidget *create_mixer_controls(struct alsa_card *card) {
  GtkWidget *top = gtk_frame_new(NULL);
  gtk_widget_add_css_class(top, "window-frame");

  GtkWidget *mixer_top = gtk_grid_new();
  gtk_widget_add_css_class(mixer_top, "window-content");
  gtk_widget_add_css_class(mixer_top, "top-level-content");
  gtk_widget_add_css_class(mixer_top, "window-mixer");
  gtk_frame_set_child(GTK_FRAME(top), mixer_top);

  gtk_widget_set_halign(mixer_top, GTK_ALIGN_CENTER);
  gtk_widget_set_valign(mixer_top, GTK_ALIGN_START);
  gtk_grid_set_column_homogeneous(GTK_GRID(mixer_top), TRUE);
  gtk_grid_set_column_spacing(GTK_GRID(mixer_top), 6);
  gtk_grid_set_row_spacing(GTK_GRID(mixer_top), 6);

  GArray *elems = card->elems;

  struct mixer_state *state = g_new0(struct mixer_state, 1);
  state->card = card;
  state->top = top;
  state->mixer_top = mixer_top;
  state->mix_count = card->routing_in_count[PC_MIX];
  state->input_count = card->routing_out_count[PC_MIX];
  state->pair_count = state->mix_count / 2;
  state->input_pair_count = state->input_count / 2;
  if (state->mix_count > 0) {
    state->mix_labels_left = g_new0(GtkWidget *, state->mix_count);
    state->mix_labels_right = g_new0(GtkWidget *, state->mix_count);
  }

  if (state->mix_count > 0 && state->input_count > 0) {
    state->stacks = g_new0(GtkWidget **, state->mix_count);
    state->gain_widgets = g_new0(GtkWidget **, state->mix_count);
    state->elems = g_new0(struct alsa_elem **, state->mix_count);

    for (int i = 0; i < state->mix_count; i++) {
      state->stacks[i] = g_new0(GtkWidget *, state->input_count);
      state->gain_widgets[i] = g_new0(GtkWidget *, state->input_count);
      state->elems[i] = g_new0(struct alsa_elem *, state->input_count);
    }
  }

  if (state->pair_count > 0)
    state->pairs = g_new0(struct mixer_pair, state->pair_count);
  if (state->input_pair_count > 0)
    state->input_pairs = g_new0(struct mixer_input_pair, state->input_pair_count);

  if (state->mix_count > 0)
    state->mix_pair_lookup = g_new0(struct mixer_pair *, state->mix_count);
  if (state->input_count > 0)
    state->input_pair_lookup = g_new0(struct mixer_input_pair *, state->input_count);

  g_object_set_data_full(G_OBJECT(top), "mixer-state", state, mixer_state_free);

  // create the Mix X labels on the left and right of the grid
  for (int i = 0; i < card->routing_in_count[PC_MIX]; i++) {
    char name[10];
    snprintf(name, 10, "Mix %c", i + 'A');

    GtkWidget *l_left = state->mix_labels_left ?
      (state->mix_labels_left[i] = gtk_label_new(name)) :
      gtk_label_new(name);
    gtk_grid_attach(
      GTK_GRID(mixer_top), l_left,
      0, i + 2, 1, 1
    );

    GtkWidget *l_right = state->mix_labels_right ?
      (state->mix_labels_right[i] = gtk_label_new(name)) :
      gtk_label_new(name);
    gtk_grid_attach(
      GTK_GRID(mixer_top), l_right,
      card->routing_out_count[PC_MIX] + 1, i + 2, 1, 1
    );
  }

  // go through each element and create the mixer
  for (int i = 0; i < elems->len; i++) {
    struct alsa_elem *elem = &g_array_index(elems, struct alsa_elem, i);

    // if no card entry, it's an empty slot
    if (!elem->card)
      continue;

    // looking for "Mix X Input Y Playback Volume"
    // or "Matrix Y Mix X Playback Volume" elements (Gen 1)
    if (!strstr(elem->name, "Playback Volume"))
      continue;
    if (strncmp(elem->name, "Mix ", 4) &&
        strncmp(elem->name, "Matrix ", 7))
      continue;

    char *mix_str = strstr(elem->name, "Mix ");
    if (!mix_str)
      continue;

    // extract the mix number and input number from the element name
    int mix_num = mix_str[4] - 'A';
    int input_num = get_num_from_string(elem->name) - 1;

    if (mix_num >= MAX_MIX_OUT) {
      printf("mix_num %d >= MAX_MIX_OUT %d\n", mix_num, MAX_MIX_OUT);
      continue;
    }

    if (mix_num < 0 || mix_num >= state->mix_count)
      continue;

    if (input_num < 0 || input_num >= state->input_count) {
      printf(
        "input_num %d out of range (max %d) for mix %d\n",
        input_num,
        state->input_count,
        mix_num
      );
      continue;
    }

    // create the gain control and attach to the grid
    GtkWidget *w = make_gain_alsa_elem(elem, 1, WIDGET_GAIN_TAPER_LOG, 0);
    GtkWidget *stack = gtk_stack_new();
    gtk_widget_set_hexpand(stack, TRUE);
    gtk_widget_set_vexpand(stack, TRUE);
    gtk_stack_add_named(GTK_STACK(stack), w, STACK_PAGE_SPLIT);
    gtk_stack_set_visible_child_name(GTK_STACK(stack), STACK_PAGE_SPLIT);
    gtk_grid_attach(GTK_GRID(mixer_top), stack, input_num + 1, mix_num + 2, 1, 1);

    // look up the r_snk entry for the mixer input number
    struct routing_snk *r_snk = get_mixer_r_snk(card, input_num + 1);
    if (!r_snk) {
      printf("missing mixer input %d\n", input_num);
      continue;
    }

    // lookup the top label for the mixer input
    GtkWidget *l_top = r_snk->mixer_label_top;

    // if the top label doesn't already exist the bottom doesn't
    // either; create them both and attach to the grid
    if (!l_top) {
      l_top = r_snk->mixer_label_top = gtk_label_new("");
      GtkWidget *l_bottom = r_snk->mixer_label_bottom = gtk_label_new("");
      gtk_widget_add_css_class(l_top, "mixer-label");
      gtk_widget_add_css_class(l_bottom, "mixer-label");

      gtk_grid_attach(
        GTK_GRID(mixer_top), l_top,
        input_num, (input_num + 1) % 2, 3, 1
      );
      gtk_grid_attach(
        GTK_GRID(mixer_top), l_bottom,
        input_num, card->routing_in_count[PC_MIX] + input_num % 2 + 2, 3, 1
      );
    }

    GtkWidget *mix_label_left =
      (state->mix_labels_left && mix_num < state->mix_count) ?
        state->mix_labels_left[mix_num] : NULL;
    GtkWidget *mix_label_right =
      (state->mix_labels_right && mix_num < state->mix_count) ?
        state->mix_labels_right[mix_num] : NULL;
    g_object_set_data(G_OBJECT(w), "mix_label_left", mix_label_left);
    g_object_set_data(G_OBJECT(w), "mix_label_right", mix_label_right);
    g_object_set_data(G_OBJECT(w), "source_label_top", r_snk->mixer_label_top);
    g_object_set_data(G_OBJECT(w), "source_label_bottom", r_snk->mixer_label_bottom);

    // add hover controller to the gain widget
    add_mixer_hover_controller(w);

    if (state->stacks)
      state->stacks[mix_num][input_num] = stack;
    if (state->gain_widgets)
      state->gain_widgets[mix_num][input_num] = w;
    if (state->elems)
      state->elems[mix_num][input_num] = elem;

  }

  mixer_state_init_combined_cells(state);
  mixer_state_init_input_pairs(state);
  mixer_state_init_stereo_blocks(state);

  for (int i = 0; i < state->pair_count; i++) {
    struct mixer_pair *pair = &state->pairs[i];

    if (state->mix_pair_lookup) {
      if (pair->left_mix >= 0 && pair->left_mix < state->mix_count)
        state->mix_pair_lookup[pair->left_mix] = pair;
      if (pair->right_mix >= 0 && pair->right_mix < state->mix_count)
        state->mix_pair_lookup[pair->right_mix] = pair;
    }

    GtkWidget *toggle_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_halign(toggle_box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(toggle_box, GTK_ALIGN_CENTER);

    GtkWidget *label = gtk_label_new(NULL);
    gtk_widget_add_css_class(label, "mixer-label");
    pair->toggle_label = label;
    gtk_box_append(GTK_BOX(toggle_box), label);

    GtkWidget *toggle = gtk_switch_new();
    gtk_box_append(GTK_BOX(toggle_box), toggle);
    pair->toggle_box = toggle_box;
    pair->toggle_switch = GTK_SWITCH(toggle);

    g_signal_connect(
      toggle,
      "notify::active",
      G_CALLBACK(mixer_pair_toggle_notify),
      pair
    );

    char tooltip[64];
    snprintf(
      tooltip,
      sizeof(tooltip),
      "Combine Mix %c/%c into stereo",
      'A' + pair->left_mix,
      'A' + pair->right_mix
    );
    gtk_widget_set_tooltip_text(toggle_box, tooltip);

    gtk_grid_attach(
      GTK_GRID(mixer_top),
      toggle_box,
      state->input_count + 2,
      pair->left_mix + 2,
      1,
      2
    );

    gtk_switch_set_active(pair->toggle_switch, FALSE);
    pair->combined = TRUE;
    mixer_pair_set_combined(pair, FALSE);
  }

  for (int i = 0; i < state->input_pair_count; i++) {
    struct mixer_input_pair *pair = &state->input_pairs[i];

    if (state->input_pair_lookup) {
      if (pair->left_input >= 0 && pair->left_input < state->input_count)
        state->input_pair_lookup[pair->left_input] = pair;
      if (pair->right_input >= 0 && pair->right_input < state->input_count)
        state->input_pair_lookup[pair->right_input] = pair;
    }

    GtkWidget *toggle_box = gtk_box_new(GTK_ORIENTATION_VERTICAL, 4);
    gtk_widget_set_halign(toggle_box, GTK_ALIGN_CENTER);
    gtk_widget_set_valign(toggle_box, GTK_ALIGN_CENTER);

    GtkWidget *label = gtk_label_new(NULL);
    gtk_widget_add_css_class(label, "mixer-label");
    pair->toggle_label = label;
    gtk_box_append(GTK_BOX(toggle_box), label);

    GtkWidget *toggle = gtk_switch_new();
    gtk_box_append(GTK_BOX(toggle_box), toggle);
    pair->toggle_box = toggle_box;
    pair->toggle_switch = GTK_SWITCH(toggle);

    g_signal_connect(
      toggle,
      "notify::active",
      G_CALLBACK(mixer_input_pair_toggle_notify),
      pair
    );

    char tooltip[64];
    snprintf(
      tooltip,
      sizeof(tooltip),
      "Link Inputs %d/%d into stereo",
      pair->left_input + 1,
      pair->right_input + 1
    );
    gtk_widget_set_tooltip_text(toggle_box, tooltip);

    gtk_grid_attach(
      GTK_GRID(mixer_top),
      toggle_box,
      pair->left_input + 1,
      state->mix_count + 3,
      2,
      1
    );

    gtk_switch_set_active(pair->toggle_switch, FALSE);
    pair->combined = TRUE;
    mixer_input_pair_set_combined(pair, FALSE);
  }

  mixer_state_update_stereo_blocks(state);
  mixer_state_update_all_pages(state);

  update_mixer_labels(card);

  return top;
}

void update_mixer_labels(struct alsa_card *card) {
  for (int i = 0; i < card->routing_snks->len; i++) {
    struct routing_snk *r_snk = &g_array_index(
      card->routing_snks, struct routing_snk, i
    );
    struct alsa_elem *elem = r_snk->elem;

    if (elem->port_category != PC_MIX)
      continue;

    int routing_src_idx = alsa_get_elem_value(elem);

    struct routing_src *r_src = &g_array_index(
      card->routing_srcs, struct routing_src, routing_src_idx
    );

    if (r_snk->mixer_label_top) {
      gtk_label_set_text(GTK_LABEL(r_snk->mixer_label_top), r_src->name);
      gtk_label_set_text(GTK_LABEL(r_snk->mixer_label_bottom), r_src->name);
    }
  }
}
