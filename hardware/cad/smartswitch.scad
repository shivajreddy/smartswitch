// =============================================================================================
//  SmartSwitch v1 - 3D-printable retrofit actuator for US Decora (rocker) wall switches
//  OpenSCAD 2021.01 or newer.  Part selection with -D 'part="housing"' (see tools/export_stl.sh)
//
//  Coordinate system - every part is modelled in its installed position:
//    origin = centre of the wall-plate opening, on the wall plate's front face
//    +X = right, +Y = up, +Z = out of the wall (toward the room)
//
//  How it works:
//    * A printed MOUNT plate replaces nothing: it sits on top of your existing wall plate and is
//      held by the plate's own two screws (swapped for 6-32 x 5/8" flat-head screws).
//    * The HOUSING snaps onto the mount. It fits inside one 46 mm gang, so neighbours stay usable.
//    * A rocker CAP (looks and works like a big rocker) pivots on the housing; two pads on its back
//      press the real rocker. Press the cap by hand exactly like the original switch.
//    * An SG90/MG90S servo turns a CRANK that slides the cam SLIDER up or down. The slider's
//      Z-shaped window pushes the cap's follower pin to ON or OFF and then returns to neutral,
//      where the window's pocket leaves the cap completely free (lost motion = manual override).
//
//  License: MIT (see LICENSE)
// =============================================================================================

/* [Output] */
// Which part (or view) to render
part = "assembly"; // [assembly, installed, internals, mechanism, cam_detail, exploded, section, mount, housing, cap, slider, crank, print_all, interference]
// Rocker / cap position shown in assembly views
cap_state = "off"; // [off, on]
// Slider position shown in assembly views
slider_state = "neutral"; // [neutral, push_on, push_off]

/* [Your switch - measure these (see docs/build-guide.md)] */
// Width of the rocker paddle (X)
rocker_w = 29.0;
// Height of the rocker paddle (Y)
rocker_h = 61.0;
// Height of the raised end of the rocker above the wall-plate face
rocker_high = 4.5;
// Height of the pressed-in end of the rocker above the wall-plate face
rocker_low = 0.5;

/* [Wall plate standard (Decora / designer, NEMA WD-6)] */
// Plate opening width (1.31")
opening_w = 33.3;
// Plate opening height (2.63")
opening_h = 66.7;
// Distance between the two plate screws of one gang (3.81")
plate_screw_spacing = 96.8;
// Gang-to-gang pitch (1.812") - the housing stays inside one gang
gang_pitch = 46.04;

/* [Device envelope] */
body_w = 44.0;   // must stay below gang_pitch so neighbouring switches remain usable
body_d = 18.0;   // depth from the wall-plate face
wall = 1.6;
front_t = 1.6;
corner_r = 4.0;

/* [Printing] */
clr = 0.2;       // general fit clearance
$fn = 40;

// ---------------------------------------------------------------------------------------------
//  Derived geometry
// ---------------------------------------------------------------------------------------------
theta = atan((rocker_high - rocker_low) / rocker_h);  // rocker tilt each side of flat (deg)
rocker_mid_z = (rocker_high + rocker_low) / 2;

in_x = body_w / 2 - wall;          // inner half-width (20.4)
front_in_z = body_d - front_t;     // inner face of the front wall (16.4)

// Cap
cap_w = 34.0;
cap_h = 64.0;                      // covers the rocker (+/-30.5) with margin
cap_skin = 1.8;
cap_skirt_t = 1.4;
cap_skirt_bottom = 6.0;
pivot_z = 9.5;                     // cap pivot height (X axis at Y = 0)
pad_y = 25.0;                      // pads press the rocker this far from its pivot
pad_halfw = 12.0;
pad_r = 1.0;
pad_tip_z = rocker_mid_z + 0.2;    // 0.2 mm free play before a pad touches the rocker
pin_d = 3.0;                       // cap pivot pins, follower pin, crank pin
follower_y = -25.0;
follower_len = 2.9;                // from the cap skirt (x = 17) into the slider
magnet_y = 25.0;                   // reed-switch magnet in the left skirt
magnet_z = 10.5;
magnet_d = 3.0; magnet_h = 2.0;

win_gap_x = 0.6;                   // housing front window around the cap
win_gap_y = 0.8;

// Servo (SG90 / MG90S, mounting ears cut off) - lying flat, output shaft along +X
servo_L = 23.1;   // along Y
servo_W = 12.2;   // along Z
servo_H = 22.7;   // along X (body only)
servo_tower = 4.0;
servo_shaft_from_end = 5.9;
horn_face = 30.5;                  // horn outer face, measured from the servo bottom face
servo_x0 = -15.4;                  // servo bottom face (X)
servo_z0 = 2.6;                    // servo resting on the mount plate
servo_top_y = -(cap_h / 2) - 1.0;  // servo end next to the cap
servo_bot_y = servo_top_y - servo_L;
shaft_y = servo_bot_y + servo_shaft_from_end;   // output shaft (Y)
shaft_z = servo_z0 + servo_W / 2;               // output shaft (Z)

// Crank on the servo horn
crank_t = 2.4;
crank_pocket = 1.0;
crank_r = 5.5;                     // pin radius from the shaft
crank_x0 = servo_x0 + horn_face - crank_pocket;   // crank underside (X)
crank_x1 = crank_x0 + crank_t;                     // crank outer face (X)
crank_pin_len = 3.4;

// Slider (cam plate) in the right-hand side channel
slider_x0 = 18.0;
slider_x1 = 20.2;
slider_z0 = 4.5;
slider_z1 = front_in_z - 0.2;
pin_clr = 0.15;
// Cam window (pin-centre coordinates relative to the follower's neutral position)
a_follow = abs(follower_y) * sin(theta);  // follower travel each side of neutral
cam_c = 0.5;                       // free play around the follower when parked
cam_p = 1.2;                       // half-length of the parking pocket
cam_push = 0.92 * a_follow;        // push to 92 % of the travel; the rocker snaps over before that
cam_gamma = 50;                    // ramp angle (deg)
cam_lr = (a_follow + cam_c + cam_push) / tan(cam_gamma);
cam_dwell = 0.6;
cam_y1 = cam_p + cam_lr + cam_dwell;    // = slider travel needed for one push
fork_y = shaft_y - follower_y;          // crank fork position (slider-local)
slider_y_top = cam_y1 + pin_d / 2 + pin_clr + 1.2;
slider_y_bot = fork_y - pin_d / 2 - pin_clr - 1.2;
slider_travel = cam_y1;

// Housing vertical extent (derived from the zones)
xiao_l = 21.0; xiao_w = 17.8; xiao_usb_overhang = 0.8;
top_zone_y0 = cap_h / 2 + 1.0 + 0.6;              // battery / XIAO start (y)
top_in_y = top_zone_y0 + xiao_l + 0.2;            // inner face of the top wall
bot_in_y = min(servo_bot_y - 0.2, follower_y + slider_y_bot - slider_travel - 0.3);
body_y0 = bot_in_y - wall;
body_y1 = top_in_y + wall;

// Mount plate
mount_t = 2.4;
flange_t = 1.2;                    // edge flange the housing's snap lips hook behind
flange_w = 1.4;
mount_x = in_x - clr;
mount_y0 = bot_in_y + clr;
mount_y1 = top_in_y - clr;
screw_d = 3.6;  screw_head_d = 7.0;   // #6 flat head (82 deg)
screw_y = plate_screw_spacing / 2;

// Snap lips (on the housing side walls)
lip_depth = 0.8;
lip_spans = [[8, 28], [mount_y0 + 2, mount_y0 + 16]];

// Battery + electronics (reference only)
batt = [40, 20, 9];                // 902040 / 802040 Li-Po incl. PCM

function cam_state_y() = slider_state == "push_on" ? -slider_travel :
                         slider_state == "push_off" ? slider_travel : 0;
function cap_angle() = cap_state == "on" ? -theta : theta;  // rotation about X (deg)

// ---------------------------------------------------------------------------------------------
//  Helpers
// ---------------------------------------------------------------------------------------------
module rrect(w, h, r) { offset(r) offset(delta = -r) square([w, h], center = true); }

module rbox(x0, x1, y0, y1, z0, z1, r = 0) {
    translate([0, 0, z0]) linear_extrude(z1 - z0)
        translate([(x0 + x1) / 2, (y0 + y1) / 2])
            if (r > 0) rrect(x1 - x0, y1 - y0, r); else square([x1 - x0, y1 - y0], center = true);
}

module xcyl(x0, x1, y, z, d) { translate([x0, y, z]) rotate([0, 90, 0]) cylinder(d = d, h = x1 - x0); }

// =============================================================================================
//  MOUNT PLATE - sits on the wall plate, held by the two plate screws
// =============================================================================================
module mount() {
    difference() {
        rbox(-mount_x, mount_x, mount_y0, mount_y1, 0, mount_t, 2);
        // switch window (clears the switch face that pokes through the wall plate)
        rbox(-(opening_w / 2 + 0.5), opening_w / 2 + 0.5, -(opening_h / 2 + 0.5), opening_h / 2 + 0.5, -1, mount_t + 1, 1.5);
        // countersunk #6 flat-head screws (82 deg)
        for (sy = [-1, 1]) translate([0, sy * screw_y, 0]) {
            translate([0, 0, -1]) cylinder(d = screw_d, h = mount_t + 2);
            translate([0, 0, mount_t - (screw_head_d - screw_d) / 2 / tan(41)])
                cylinder(d1 = screw_d, d2 = screw_head_d, h = (screw_head_d - screw_d) / 2 / tan(41) + 0.01);
            translate([0, 0, mount_t]) cylinder(d = screw_head_d, h = 1);
        }
        // rebates behind the long edges -> 1.2 mm flanges for the housing's snap lips
        for (sx = [-1, 1])
            translate([sx * (mount_x - flange_w / 2), (mount_y0 + mount_y1) / 2, flange_t / 2 - 0.01])
                cube([flange_w + 0.02, mount_y1 - mount_y0 + 2, flange_t + 0.02], center = true);
        // lead-in chamfer on the front edge of the flanges
        for (sx = [-1, 1]) translate([sx * mount_x, (mount_y0 + mount_y1) / 2, mount_t])
            rotate([0, 45, 0]) cube([0.9, mount_y1 - mount_y0 + 2, 0.9], center = true);
        // "UP" mark
        translate([-8, mount_y1 - 9, mount_t - 0.4]) linear_extrude(1)
            text("UP", size = 5, font = "Liberation Sans:style=Bold", halign = "left");
    }
}

// =============================================================================================
//  CAP - the big rocker you press
// =============================================================================================
module cap_body() {
    difference() {
        union() {
            // front skin
            rbox(-cap_w / 2, cap_w / 2, -cap_h / 2, cap_h / 2, body_d - cap_skin, body_d, 1.5);
            // side skirts
            for (sx = [-1, 1])
                rbox(sx > 0 ? cap_w / 2 - cap_skirt_t : -cap_w / 2, sx > 0 ? cap_w / 2 : -cap_w / 2 + cap_skirt_t,
                     -cap_h / 2, cap_h / 2, cap_skirt_bottom, body_d - cap_skin + 0.01);
            // pads that press the real rocker (rounded tips)
            for (sy = [-1, 1]) {
                rbox(-pad_halfw, pad_halfw, sy * pad_y - pad_r, sy * pad_y + pad_r, pad_tip_z + pad_r, body_d - cap_skin + 0.01);
                translate([-pad_halfw, sy * pad_y, pad_tip_z + pad_r]) rotate([0, 90, 0])
                    cylinder(r = pad_r, h = 2 * pad_halfw);
            }
            // ribs joining pads to skirts
            for (sy = [-1, 1]) for (sx = [-1, 1])
                rbox(sx > 0 ? pad_halfw - 0.01 : -cap_w / 2 + 0.5, sx > 0 ? cap_w / 2 - 0.5 : -pad_halfw + 0.01,
                     sy * pad_y - 0.8, sy * pad_y + 0.8, 8.0, body_d - cap_skin + 0.01);
            // pivot pins (X axis through y = 0, z = pivot_z)
            for (sx = [-1, 1])
                xcyl(sx > 0 ? cap_w / 2 - 0.5 : -(cap_w / 2 + 2.6), sx > 0 ? cap_w / 2 + 2.6 : -cap_w / 2 + 0.5, 0, pivot_z, pin_d);
            // pivot pin bosses on the skirts
            for (sx = [-1, 1]) xcyl(sx > 0 ? cap_w / 2 - cap_skirt_t - 1.0 : -cap_w / 2, sx > 0 ? cap_w / 2 : -cap_w / 2 + cap_skirt_t + 1.0, 0, pivot_z, 6.0);
            // follower pin (right skirt) - driven by the slider's cam window
            xcyl(cap_w / 2 - 0.5, cap_w / 2 + follower_len, follower_y, pivot_z, pin_d);
            xcyl(cap_w / 2 - cap_skirt_t - 1.0, cap_w / 2, follower_y, pivot_z, 6.0);
            // magnet boss (left skirt) for the reed-switch position sensor
            rbox(-cap_w / 2, -cap_w / 2 + cap_skirt_t + 1.2, magnet_y - 2.6, magnet_y + 2.6, magnet_z - 2.6, magnet_z + 2.6);
        }
        // magnet pocket, opening toward the reed switch (outer face of the left skirt)
        xcyl(-cap_w / 2 - 0.1, -cap_w / 2 + magnet_h + 0.2, magnet_y, magnet_z, magnet_d + 0.25);
        // keep the cap clear of the mount plate when tilted
        translate([0, 0, -50]) cube([100, 200, 100], center = true);
    }
}

module cap() {
    // tilt about the pivot axis to the requested rocker state
    translate([0, 0, pivot_z]) rotate([cap_angle(), 0, 0]) translate([0, 0, -pivot_z]) cap_body();
}

// =============================================================================================
//  SLIDER - cam plate driven by the servo crank
// =============================================================================================
// pin-centre region of the cam window (slider-local y, z relative to the follower's neutral)
function cam_path() = [
    [-cam_y1, -(a_follow + cam_c)],
    [ cam_p,  -(a_follow + cam_c)],
    [ cam_p + cam_lr,  cam_push],      // ON ramp: slider moves down, follower is pushed up (+Z)
    [ cam_y1,  cam_push],
    [ cam_y1,  a_follow + cam_c],
    [-cam_p,   a_follow + cam_c],
    [-cam_p - cam_lr, -cam_push],      // OFF ramp: slider moves up, follower is pushed down
    [-cam_y1, -cam_push],
];

module slider_profile() {   // 2D in (slider-local y, world z)
    difference() {
        translate([slider_y_bot, slider_z0]) square([slider_y_top - slider_y_bot, slider_z1 - slider_z0]);
        // cam window = pin-centre region grown by pin radius + clearance
        translate([0, pivot_z]) offset(r = pin_d / 2 + pin_clr) polygon(cam_path());
        // entry slot for the follower pin (open toward the front: install the slider last)
        translate([-(pin_d / 2 + pin_clr), pivot_z + a_follow + cam_c]) square([pin_d + 2 * pin_clr, 20]);
        // crank fork, open toward the front
        translate([fork_y - (pin_d / 2 + pin_clr), shaft_z + crank_r * cos(70) - pin_d / 2 - 0.4])
            square([pin_d + 2 * pin_clr, 20]);
    }
}

module slider_body() {
    // place the (y, z) profile: extrude along X
    translate([slider_x0, follower_y, 0]) rotate([90, 0, 90]) linear_extrude(slider_x1 - slider_x0) slider_profile();
}

module slider() { translate([0, cam_state_y(), 0]) slider_body(); }

// =============================================================================================
//  CRANK - glued onto the trimmed stock single-arm servo horn
// =============================================================================================
module crank_body() {   // modelled with the shaft along +X at (shaft_y, shaft_z), pin toward +Z
    difference() {
        union() {
            hull() {
                xcyl(crank_x0, crank_x1, shaft_y, shaft_z, 10);
                xcyl(crank_x0, crank_x1, shaft_y, shaft_z + crank_r, 3.8);
            }
            xcyl(crank_x1 - 0.01, crank_x1 + crank_pin_len, shaft_y, shaft_z + crank_r, pin_d);
        }
        // clearance hole for the horn's centre screw head
        xcyl(crank_x0 - 1, crank_x1 + 1, shaft_y, shaft_z, 4.4);
        // pocket for the stock horn: hub + arm (arm trimmed to ~8 mm from the centre)
        xcyl(crank_x0 - 1, crank_x0 + crank_pocket, shaft_y, shaft_z, 7.8);
        translate([crank_x0 - 1, shaft_y - 2.4, shaft_z]) cube([crank_pocket + 1, 4.8, 8.4]);
    }
}

function crank_angle() = slider_state == "push_on" ? asin(slider_travel / crank_r) :
                         slider_state == "push_off" ? -asin(slider_travel / crank_r) : 0;

module crank() {
    translate([0, shaft_y, shaft_z]) rotate([crank_angle(), 0, 0]) translate([0, -shaft_y, -shaft_z]) crank_body();
}

// =============================================================================================
//  HOUSING
// =============================================================================================
module housing_shell() {
    difference() {
        // outer shell with rounded vertical edges and a chamfered front edge
        hull() {
            rbox(-body_w / 2, body_w / 2, body_y0, body_y1, 0, body_d - 1.2, corner_r);
            rbox(-body_w / 2 + 1.2, body_w / 2 - 1.2, body_y0 + 1.2, body_y1 - 1.2, 0, body_d, corner_r - 1.2);
        }
        // cavity, open at the back
        rbox(-in_x, in_x, bot_in_y, top_in_y, -1, front_in_z, 0.8);
        // window for the cap
        rbox(-(cap_w / 2 + win_gap_x), cap_w / 2 + win_gap_x, -(cap_h / 2 + win_gap_y), cap_h / 2 + win_gap_y,
             front_in_z - 1, body_d + 1, 1.8);
    }
}

module housing() {
    xiao_y0 = top_zone_y0;
    difference() {
        union() {
            housing_shell();
            // --- cap pivot bosses with blind holes -------------------------------------------
            for (sx = [-1, 1]) difference() {
                rbox(sx > 0 ? 18.2 : -in_x - 0.01, sx > 0 ? in_x + 0.01 : -18.2, -3.5, 3.5, 6.0, front_in_z + 0.01);
                xcyl(sx > 0 ? 18.0 : -19.9, sx > 0 ? 19.9 : -18.0, 0, pivot_z, pin_d + 0.3);
                // lead-in ramp from the back so the cap pins snap in
                translate([sx * 18.2, 0, 6.0]) rotate([0, sx * 45, 0]) cube([2.4, 7.2, 2.4], center = true);
                translate([sx > 0 ? 18.0 : -19.9, -(pin_d + 0.3) / 2, 5.0]) cube([1.9, pin_d + 0.3, pivot_z - 5.0]);
            }
            // --- snap lips that hook behind the mount plate flanges -------------------------
            for (sx = [-1, 1]) for (sp = lip_spans)
                translate([sx * in_x, sp[0], 0]) rotate([90, 0, 0]) mirror([0, 0, 1])
                    linear_extrude(sp[1] - sp[0])
                        polygon(sx > 0 ? [[0.01, 1.0], [-lip_depth, 1.0], [0.01, 0.2]]
                                       : [[-0.01, 1.0], [lip_depth, 1.0], [-0.01, 0.2]]);
            // --- servo cradle -----------------------------------------------------------------
            // end stop between the servo and the cap, open on the cable side (left)
            rbox(-8, servo_x0 + servo_H + 1.4, servo_top_y + 0.2, servo_top_y + 1.0, servo_z0, 12.0);
            // side rib on the horn side, under the tower
            rbox(servo_x0 + servo_H + 0.2, servo_x0 + servo_H + 1.4, shaft_y + 6.6, servo_top_y, servo_z0, front_in_z + 0.01);
            rbox(servo_x0 + servo_H + 0.2, servo_x0 + servo_H + 1.4, servo_top_y - 0.5, servo_top_y + 1.0, servo_z0, 12.0);
            // ribs from the front wall that clamp the servo against the mount plate
            for (yy = [servo_bot_y + 4, servo_top_y - 6])
                rbox(servo_x0 + 3, servo_x0 + servo_H - 3, yy - 0.8, yy + 0.8, servo_z0 + servo_W + 0.15, front_in_z + 0.01);
            // --- slider guides ------------------------------------------------------------------
            // ledge under the slider along the right wall
            rbox(19.4, in_x + 0.01, bot_in_y, -12, slider_z0 - 0.7, slider_z0 - 0.2);
            // --- reed switch cradle (left channel) ----------------------------------------------
            for (zz = [magnet_z - a_follow - 1.6, magnet_z - a_follow + 1.6])
                rbox(-in_x - 0.01, -18.6, magnet_y - 7, magnet_y + 7, zz - 0.4, zz + 0.4);
            // --- battery / XIAO bay separator under the XIAO's USB end ---------------------------
            rbox(-in_x - 0.01, in_x + 0.01, top_zone_y0 - 1.2, top_zone_y0 - 0.6, 2.4 + clr, 6.0);
        }
        // USB-C opening in the top wall (XIAO centred, components up)
        translate([0, top_in_y - 1, 12.9 + 1.6]) rotate([-90, 0, 0])
            linear_extrude(wall + 2) rrect(9.4, 3.8, 1.3);
        // pinhole for the pair / reset button
        translate([14, top_zone_y0 + 11, front_in_z - 1]) cylinder(d = 2.0, h = front_t + 2);
        // thin LED window (0.5 mm skin) over the XIAO's LEDs
        rbox(-6, 6, top_in_y - 6.0, top_in_y - 1.2, front_in_z - 0.01, body_d - 0.5, 0.8);
        // pry notches at the bottom corners for removing the housing
        for (sx = [-1, 1]) translate([sx * (body_w / 2), body_y0 + 4, 0]) cube([3, 6, 3], center = true);
    }
}

// =============================================================================================
//  Reference models (not printed) - wall plate, switch, servo, battery, XIAO
// =============================================================================================
module ref_wallplate() {
    color("ivory", 0.9) difference() {
        translate([gang_pitch / 2, 0, -5]) rbox(-115.8 / 2, 115.8 / 2, -57.15, 57.15, 0, 5, 3);
        for (gx = [0, gang_pitch]) translate([gx, 0, 0]) rbox(-opening_w / 2, opening_w / 2, -opening_h / 2, opening_h / 2, -10, 10, 1);
    }
}

module ref_rocker() {
    color("white") {
        rbox(-opening_w / 2 + 0.2, opening_w / 2 - 0.2, -opening_h / 2 + 0.2, opening_h / 2 - 0.2, -3, 1.0, 1);
        translate([0, 0, rocker_mid_z]) rotate([cap_angle(), 0, 0])
            translate([0, 0, -2]) rbox(-rocker_w / 2, rocker_w / 2, -rocker_h / 2, rocker_h / 2, 0, 2, 1);
    }
}

module ref_servo() {
    color("royalblue") {
        translate([servo_x0, servo_bot_y, servo_z0]) cube([servo_H, servo_L, servo_W]);
        xcyl(servo_x0 + servo_H - 0.01, servo_x0 + servo_H + servo_tower, shaft_y, shaft_z, 11.8);
    }
    color("white") xcyl(servo_x0 + servo_H + servo_tower, crank_x0 + crank_pocket, shaft_y, shaft_z, 7.4);
    // cable leaving the end next to the cap
    color("orange") rbox(servo_x0 + 0.5, servo_x0 + 4.0, servo_top_y, servo_top_y + 0.8, servo_z0 + 0.5, servo_z0 + 1.6);
}

module ref_electronics() {
    color("silver") rbox(-batt[0] / 2, batt[0] / 2, top_zone_y0, top_zone_y0 + batt[1], mount_t + 0.2, mount_t + 0.2 + batt[2], 1);
    color("darkgreen") rbox(-xiao_w / 2, xiao_w / 2, top_zone_y0, top_zone_y0 + xiao_l, 11.9, 12.9);
    color("gray") rbox(-4.5, 4.5, top_in_y - 7.4 + xiao_usb_overhang, top_in_y + xiao_usb_overhang, 12.9, 16.1);
    color("black") rbox(11, 17, top_zone_y0 + 8, top_zone_y0 + 14, 11.9, 16.2);   // 6x6 tact switch
    color("lightgray") translate([-19.4, magnet_y - 7, magnet_z - a_follow]) rotate([-90, 0, 0]) cylinder(d = 2, h = 14);  // reed
}

// =============================================================================================
//  Views
// =============================================================================================
module assembly(explode = 0) {
    ref_wallplate();
    ref_rocker();
    color("gainsboro") translate([0, 0, 0 * explode]) mount();
    translate([0, 0, 1.0 * explode]) { ref_servo(); ref_electronics(); color("salmon") crank(); }
    color("gold") translate([0, 0, 1.6 * explode]) slider();
    color("whitesmoke") translate([0, 0, 2.4 * explode]) cap();
    color("lightsteelblue", 0.45) translate([0, 0, 3.2 * explode]) housing();
}

// All printable parts laid out flat, in print orientation
module print_all() {
    // mount: back face down
    translate([-70, 0, 0]) mount();
    // housing: front face down
    translate([0, 0, body_d]) mirror([0, 0, 1]) housing();
    // cap: front face down
    translate([55, 0, body_d]) mirror([0, 0, 1]) cap_body();
    // slider: lying on its side
    translate([90, 20, 0]) rotate([0, -90, 0]) translate([-slider_x0, -follower_y, 0]) slider_body();
    // crank: pocket face down
    translate([95, -40, 0]) rotate([0, -90, 0]) translate([-crank_x0, -shaft_y, -shaft_z]) crank_body();
}

module interference() {
    // every printed part against every other, in all six cap/slider combinations - should render EMPTY
    for (cs = [0, 1]) for (ss = [0, 1, 2]) {
        a = cs == 0 ? theta : -theta;
        sy = [0, -slider_travel, slider_travel][ss];
        ca = [0, asin(slider_travel / crank_r), -asin(slider_travel / crank_r)][ss];
        intersection() {
            translate([0, 0, pivot_z]) rotate([a, 0, 0]) translate([0, 0, -pivot_z]) cap_body();
            union() { housing(); translate([0, sy, 0]) slider_body(); mount(); }
        }
        intersection() {
            translate([0, sy, 0]) slider_body();
            union() { housing(); mount();
                      translate([0, shaft_y, shaft_z]) rotate([ca, 0, 0]) translate([0, -shaft_y, -shaft_z]) crank_body(); }
        }
    }
}

module installed() {
    ref_wallplate();
    color("white") housing();
    color("white") cap();
}

module internals() {
    color("gainsboro") mount();
    ref_rocker();
    ref_servo(); ref_electronics();
    color("salmon") crank();
    color("gold") slider();
    color("whitesmoke") cap();
}

module mechanism() {
    // the moving parts only, seen from the right: rocker, cap, slider, crank, servo
    ref_rocker();
    ref_servo();
    color("salmon") crank();
    color("gold") slider();
    color("whitesmoke", 0.85) cap();
}

module cam_detail() {
    // side view of the drive: slider window, follower pin (red), crank (salmon), cap skirt (grey)
    color("gold") slider();
    color("salmon") crank();
    color("royalblue") xcyl(servo_x0 + servo_H - 0.01, servo_x0 + servo_H + servo_tower, shaft_y, shaft_z, 11.8);
    translate([0, 0, pivot_z]) rotate([cap_angle(), 0, 0]) translate([0, 0, -pivot_z]) {
        color("red") xcyl(cap_w / 2 - 0.5, cap_w / 2 + follower_len + 1.5, follower_y, pivot_z, pin_d);
        color("silver", 0.6) intersection() { cap_body(); translate([0, -36, 0]) cube([40, 34, 60], center = true); }
    }
    // wall plate face for reference
    color("ivory") translate([10, -40, -0.6]) cube([20, 50, 0.6], center = true);
}

if (part == "assembly") assembly(0);
else if (part == "cam_detail") cam_detail();
else if (part == "installed") installed();
else if (part == "internals") internals();
else if (part == "mechanism") mechanism();
else if (part == "exploded") assembly(16);
else if (part == "section") difference() { assembly(0); translate([-200, -200, -50]) cube([200, 400, 200]); }
else if (part == "mount") mount();
else if (part == "housing") translate([0, 0, body_d]) mirror([0, 0, 1]) housing();
else if (part == "cap") translate([0, 0, body_d]) mirror([0, 0, 1]) cap_body();
else if (part == "slider") rotate([0, -90, 0]) translate([-slider_x0, -follower_y, 0]) slider_body();
else if (part == "crank") rotate([0, -90, 0]) translate([-crank_x0, -shaft_y, -shaft_z]) crank_body();
else if (part == "print_all") print_all();
else if (part == "interference") interference();
// installed-position exports used by tools/check_fit.py
else if (part == "placed_mount") mount();
else if (part == "placed_housing") housing();
else if (part == "placed_cap") cap();
else if (part == "placed_slider") slider();
else if (part == "placed_crank") crank();
else if (part == "placed_servo") ref_servo();
else if (part == "placed_electronics") ref_electronics();
else if (part == "placed_rocker") ref_rocker();

echo(str("SmartSwitch: body ", body_w, " x ", body_y1 - body_y0, " x ", body_d, " mm (y ", body_y0, " .. ", body_y1, ")"));
echo(str("rocker tilt ", theta, " deg, follower travel +/-", a_follow, " mm, slider travel +/-", slider_travel,
         " mm -> crank angle +/-", asin(slider_travel / crank_r), " deg"));
echo(str("servo shaft at y=", shaft_y, " z=", shaft_z, ", crank x ", crank_x0, "..", crank_x1, ", slider y (local) ", slider_y_bot, "..", slider_y_top));
