/*
 * panel-autohide-controller.c
 *
 * Copyright (C) 2026 yuanxing@kylinsec.com.cn
 *
 * This program is free software; you can redistribute it and/or
 * modify it under the terms of the GNU General Public License as
 * published by the Free Software Foundation; either version 2 of the
 * License, or (at your option) any later version.
 *
 * This program is distributed in the hope that it will be useful, but
 * WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * General Public License for more details.
 *
 * You should have received a copy of the GNU General Public License
 * along with this program; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin St, Fifth Floor, Boston, MA
 * 02110-1301, USA.
 */

#include <config.h>

#include <gtk/gtk.h>
#include <libpanel-util/panel-cleanup.h>

#include "panel-toplevel.h"
#include "panel-autohide-controller.h"

#define PANEL_AUTOHIDE_POLL_INTERVAL_MS 400

typedef enum {
	PANEL_AUTOHIDE_POINTER_INSIDE = 1,
	PANEL_AUTOHIDE_POINTER_OUTSIDE
} PanelAutohidePointerState;

/*
 * 每个面板的 last_pointer_over 缓存。控制器只需知道上次采样时
 * 指针是否在面板内，以便把进入/离开作为边沿而非电平来处理。
 * 缓存值为 PanelAutohidePointerState。
 */
static GHashTable *pointer_over_cache = NULL;
static guint       poll_id = 0;

static gboolean    panel_autohide_controller_poll       (gpointer data);
static gboolean    panel_autohide_controller_enter_notify (GtkWidget        *widget,
							   GdkEventCrossing *event,
							   gpointer          data);
static gboolean    panel_autohide_controller_leave_notify (GtkWidget        *widget,
							   GdkEventCrossing *event,
							   gpointer          data);

static void
panel_autohide_controller_toplevel_destroyed (GtkWidget *widget,
					      gpointer   data)
{
	if (pointer_over_cache != NULL)
		g_hash_table_remove (pointer_over_cache, widget);
}

static gboolean
panel_autohide_controller_is_target (PanelToplevel *toplevel)
{
	return !panel_toplevel_get_is_attached (toplevel) &&
	       panel_toplevel_get_auto_hide (toplevel);
}

static void panel_autohide_controller_record_pointer_state (PanelToplevel *toplevel);

static void
panel_autohide_controller_ensure_tracked (PanelToplevel *toplevel)
{
	if (g_hash_table_contains (pointer_over_cache, toplevel))
		return;

	g_signal_connect (toplevel, "destroy",
			  G_CALLBACK (panel_autohide_controller_toplevel_destroyed),
			  NULL);
	g_signal_connect (toplevel, "enter-notify-event",
			  G_CALLBACK (panel_autohide_controller_enter_notify),
			  NULL);
	g_signal_connect (toplevel, "leave-notify-event",
			  G_CALLBACK (panel_autohide_controller_leave_notify),
			  NULL);

	/* 建立跟踪后立即记录当前指针状态。 */
	panel_autohide_controller_record_pointer_state (toplevel);
}

/*
 * 记录当前指针状态。调用方应确保该面板已通过 ensure_tracked() 完成跟踪。
 */
static void
panel_autohide_controller_record_pointer_state (PanelToplevel *toplevel)
{
	gboolean pointer_over;

	if (pointer_over_cache == NULL)
		return;

	pointer_over = panel_toplevel_contains_pointer (toplevel);
	g_hash_table_insert (pointer_over_cache, toplevel,
			     GINT_TO_POINTER (pointer_over ?
					      PANEL_AUTOHIDE_POINTER_INSIDE :
					      PANEL_AUTOHIDE_POINTER_OUTSIDE));
}

/*
 * 更新单个面板的边沿状态。
 */
static void
panel_autohide_controller_update_panel (PanelToplevel *toplevel,
					gboolean       pointer_over)
{
	gpointer value;
	gboolean last_pointer_over = FALSE;

	if (pointer_over_cache == NULL)
		return;

	value = g_hash_table_lookup (pointer_over_cache, toplevel);
	if (value == NULL) {
		panel_autohide_controller_ensure_tracked (toplevel);
		value = g_hash_table_lookup (pointer_over_cache, toplevel);
	}

	if (value == NULL)
		return;

	last_pointer_over = (GPOINTER_TO_INT (value) ==
			     PANEL_AUTOHIDE_POINTER_INSIDE);

	if (last_pointer_over && !pointer_over) {
		panel_toplevel_queue_auto_hide (toplevel);
	} else if (!last_pointer_over && pointer_over) {
		panel_toplevel_queue_auto_unhide (toplevel);
	}

	g_hash_table_insert (pointer_over_cache, toplevel,
			     GINT_TO_POINTER (pointer_over ?
					      PANEL_AUTOHIDE_POINTER_INSIDE :
					      PANEL_AUTOHIDE_POINTER_OUTSIDE));
}

/*
 * 400ms 轮询兜底：根据 contains_pointer() 的边沿变化同步面板显隐。
 * 每个面板只记录上次的 last_pointer_over 状态，F→T 触发展开，
 * T→F 触发隐藏。
 */
static gboolean
panel_autohide_controller_poll (gpointer data)
{
	GSList *l;

	(void) data;

	if (pointer_over_cache == NULL)
		return G_SOURCE_CONTINUE;

	for (l = panel_toplevel_list_toplevels (); l; l = l->next) {
		PanelToplevel *toplevel = PANEL_TOPLEVEL (l->data);
		gboolean       pointer_over;

		if (!panel_autohide_controller_is_target (toplevel))
			continue;

		if (!gtk_widget_get_realized (GTK_WIDGET (toplevel)))
			continue;

		pointer_over = panel_toplevel_contains_pointer (toplevel);
		panel_autohide_controller_update_panel (toplevel, pointer_over);
	}

	return G_SOURCE_CONTINUE;
}

static void
panel_autohide_controller_cleanup (gpointer data)
{
	if (poll_id != 0) {
		g_source_remove (poll_id);
		poll_id = 0;
	}

	g_clear_pointer (&pointer_over_cache, g_hash_table_destroy);
}

void
panel_autohide_controller_init (void)
{
	GSList *l;

	if (pointer_over_cache != NULL)
		return;

	pointer_over_cache = g_hash_table_new (g_direct_hash, g_direct_equal);

	panel_cleanup_register (PANEL_CLEAN_FUNC (panel_autohide_controller_cleanup),
				NULL);

	poll_id = g_timeout_add (PANEL_AUTOHIDE_POLL_INTERVAL_MS,
				 panel_autohide_controller_poll, NULL);

	for (l = panel_toplevel_list_toplevels (); l; l = l->next) {
		PanelToplevel *toplevel = PANEL_TOPLEVEL (l->data);

		panel_autohide_controller_ensure_tracked (toplevel);
	}
}

/*
 * 原生 GTK 进入/离开事件仍为普通鼠标悬停提供即时的、事件驱动的路径。
 */
static gboolean
panel_autohide_controller_enter_notify (GtkWidget        *widget,
					GdkEventCrossing *event,
					gpointer          data)
{
	PanelToplevel *toplevel;

	g_return_val_if_fail (PANEL_IS_TOPLEVEL (widget), FALSE);

	if (event->detail == GDK_NOTIFY_INFERIOR)
		return FALSE;

	toplevel = PANEL_TOPLEVEL (widget);
	if (!panel_autohide_controller_is_target (toplevel))
		return FALSE;

	panel_autohide_controller_update_panel (toplevel, TRUE);

	return FALSE;
}

static gboolean
panel_autohide_controller_leave_notify (GtkWidget        *widget,
					GdkEventCrossing *event,
					gpointer          data)
{
	PanelToplevel *toplevel;

	g_return_val_if_fail (PANEL_IS_TOPLEVEL (widget), FALSE);

	if (event->detail == GDK_NOTIFY_INFERIOR)
		return FALSE;

	toplevel = PANEL_TOPLEVEL (widget);
	if (!panel_autohide_controller_is_target (toplevel))
		return FALSE;

	panel_autohide_controller_update_panel (toplevel, FALSE);

	return FALSE;
}

gboolean
panel_autohide_controller_show (void)
{
	GSList   *l;
	gboolean  changed = FALSE;

	if (pointer_over_cache == NULL)
		return FALSE;

	for (l = panel_toplevel_list_toplevels (); l; l = l->next) {
		PanelToplevel *toplevel = PANEL_TOPLEVEL (l->data);

		if (!panel_autohide_controller_is_target (toplevel))
			continue;

		panel_autohide_controller_ensure_tracked (toplevel);

		if (panel_toplevel_get_state (toplevel) != PANEL_STATE_NORMAL)
			changed = TRUE;

		panel_toplevel_cancel_auto_hide (toplevel);
		panel_toplevel_cancel_auto_unhide (toplevel);
		panel_toplevel_unhide (toplevel);
		panel_autohide_controller_record_pointer_state (toplevel);
	}

	return changed;
}

gboolean
panel_autohide_controller_hide (void)
{
	GSList   *l;
	gboolean  changed = FALSE;

	if (pointer_over_cache == NULL)
		return FALSE;

	for (l = panel_toplevel_list_toplevels (); l; l = l->next) {
		PanelToplevel *toplevel = PANEL_TOPLEVEL (l->data);

		if (!panel_autohide_controller_is_target (toplevel))
			continue;

		panel_autohide_controller_ensure_tracked (toplevel);

		panel_toplevel_cancel_auto_unhide (toplevel);

		if (!panel_toplevel_get_autohide_disabled (toplevel) &&
		    panel_toplevel_get_state (toplevel) == PANEL_STATE_NORMAL) {
			changed = TRUE;
			panel_toplevel_hide (toplevel, TRUE, -1);
		}

		panel_autohide_controller_record_pointer_state (toplevel);
	}

	return changed;
}
