/*
 * panel-autohide-controller.h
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

#ifndef PANEL_AUTOHIDE_CONTROLLER_H
#define PANEL_AUTOHIDE_CONTROLLER_H

#include <glib.h>

void     panel_autohide_controller_init (void);
gboolean panel_autohide_controller_show (void);
gboolean panel_autohide_controller_hide (void);

#endif /* PANEL_AUTOHIDE_CONTROLLER_H */
