/* SPDX-License-Identifier: LGPL-2.1-or-later */
#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "digi_qso.h"
#include "params/params.h"
#include "psk_macro.h"

params_t params = {.callsign.x = "ON6URE", .qth.x = "JO20bx"};
const char *digi_qso_dx(void)       { return "K1ABC"; }
const char *digi_qso_rst_sent(void) { return "579"; }
const char *digi_qso_rst_rcvd(void) { return "589"; }

int main(void)
{
    char out[128];
    const char *missing = NULL;

    assert(psk_macro_expand("<CALL> de <MYCALL> <QTH> ur <RST> tnx <RSTR> <QTH>", out, sizeof(out), &missing));
    assert(!strcmp(out, "K1ABC de ON6URE JO20bx ur 579 tnx 589 JO20bx"));
    assert(!missing);

    const char *literal = "$QTH <NAME> <RIG> <ANT>";
    assert(psk_macro_expand(literal, out, sizeof(out), &missing));
    assert(!strcmp(out, literal));

    params.qth.x[0] = '\0';
    assert(!psk_macro_expand("<MYCALL> <QTH>", out, sizeof(out), &missing));
    assert(!strcmp(missing, "<QTH>"));
    params.callsign.x[0] = '\0';
    assert(!psk_macro_expand("<MYCALL> <QTH>", out, sizeof(out), &missing));
    assert(!strcmp(missing, "<MYCALL>"));
    puts("psk_macro_test passed");
}
