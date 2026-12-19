#include "gazette.h"

#include <stdio.h>
#include <string.h>

#include "market.h"
#include "orders.h"
#include "services.h"
#include "story.h"
#include "town.h"
#include "trade.h"

#define SALT_GAZETTE 0x47415A45u

static float absf(float x) { return x < 0 ? -x : x; }

void gazette_build(const farm *f, const farmdata *fd, const gamedata *gd, int64_t now, gazette *g) {
    memset(g, 0, sizeof(*g));
    g->tip = g->news = g->contest_res = -1;
    // Il numero esce alle 6: prima vale quello del giorno precedente.
    int64_t day = now / SIM_MINUTES_PER_DAY - (now < 0 && now % SIM_MINUTES_PER_DAY);
    sim_date tmp;
    sim_date_from_minutes(now, &tmp);
    if (tmp.hour < GAZETTE_HOUR) day--;
    int64_t t = day * SIM_MINUTES_PER_DAY + GAZETTE_HOUR * 60, tomorrow = t + SIM_MINUTES_PER_DAY;
    sim_date d, dt;
    sim_date_from_minutes(t, &d);
    sim_date_from_minutes(tomorrow, &dt);
    g->date = d;
    g->weather = sim_weather_for(d.year, d.month, d.day);
    // Torre meteo: 1, 2 o 3 giorni secondo il livello.
    g->forecast_n = services_forecast_days(f, fd);
    if (g->forecast_n > GAZETTE_FORECAST) g->forecast_n = GAZETTE_FORECAST;
    {
        for (unsigned k = 0; k < g->forecast_n; k++) {
            sim_date x;
            sim_date_from_minutes(t + (int64_t)(k + 1) * SIM_MINUTES_PER_DAY, &x);
            g->forecast[k] = sim_weather_for(x.year, x.month, x.day);
        }
    }

    // Tendenze: le risorse che la fattoria sa fare con il cambio piu' forte domani.
    for (int pass = 0; pass < 2 && !g->trend_n; pass++) {
        for (unsigned r = 0; r < fd->res_count; r++) {
            if (!market_sells(fd, (int)r)) continue;
            if (pass == 0 ? !orders_can_make(f, fd, (int)r) : fd->res[r].cat != RES_RAW) continue;
            float ratio = market_factor(fd, (int)r, &dt) / market_factor(fd, (int)r, &d);
            // Inserimento in ordine di cambio (in valore assoluto).
            unsigned pos = g->trend_n;
            while (pos > 0 && absf(ratio - 1.0f) > absf(g->trend[pos - 1] - 1.0f)) pos--;
            if (pos >= GAZETTE_TRENDS) continue;
            unsigned last = g->trend_n < GAZETTE_TRENDS ? g->trend_n : GAZETTE_TRENDS - 1;
            for (unsigned k = last; k > pos; k--) g->trend_res[k] = g->trend_res[k - 1], g->trend[k] = g->trend[k - 1];
            g->trend_res[pos] = (int16_t)r;
            g->trend[pos] = ratio;
            if (g->trend_n < GAZETTE_TRENDS) g->trend_n++;
        }
    }

    g->fair_today = sim_is_fair_day(&d);
    g->fair_tomorrow = sim_is_fair_day(&dt);
    g->town_level = (uint8_t)town_level(f, fd);
    g->grand_fair = town_grand_fair(f, fd, g->fair_today ? &d : &dt);
    bool station = g->town_level >= 4;
    int64_t starts[TRADE_VENDOR_VISITS];
    unsigned n = trade_vendor_visits(t, station, starts);
    for (unsigned k = 0; k < n; k++) g->vendor_today |= starts[k] / SIM_MINUTES_PER_DAY == day;
    n = trade_vendor_visits(tomorrow, station, starts);
    for (unsigned k = 0; k < n; k++) g->vendor_tomorrow |= starts[k] / SIM_MINUTES_PER_DAY == day + 1;
    g->auction_today = d.wday == 0;
    g->auction_tomorrow = dt.wday == 0;
    if (g->auction_today || g->auction_tomorrow) {
        int32_t week = orders_week(g->auction_today ? t : tomorrow);
        if (f->auction.week == week) memcpy(g->lots, f->auction.lots, sizeof(g->lots));
        else trade_auction_lots(fd, gd, week, g->lots);
        for (unsigned k = 0; k < FARM_LOTS; k++) g->lots[k].rival = 0, g->lots[k].bid = 0; // segreti
    }
    // Voce sul cliente speciale: arriva entro 3 giorni.
    for (unsigned c = 0; c < fd->client_count; c++) {
        if (!fd->clients[c].special || f->reputation < fd->clients[c].reputation) continue;
        int32_t ym = d.year * 12 + d.month - 1;
        unsigned lday = orders_legend_day(d.year, d.month);
        if (f->legend_month != ym && lday >= (unsigned)d.day && lday <= (unsigned)d.day + 3) g->legend_rumor = true;
        lday = town_legend_day2(d.year, d.month);
        if (g->town_level >= 5 && f->town.legend2_month != ym && lday >= (unsigned)d.day && lday <= (unsigned)d.day + 3)
            g->legend_rumor = true;
    }
    // Paese: mercato coperto e lavori dell'opera in corso.
    if (g->town_level >= 3) g->market_boost_n = (uint8_t)town_market_boosted(fd, t, g->market_boost);
    g->work = (int16_t)town_current_work(f, fd);
    g->work_percent = (uint8_t)(g->work >= 0 ? town_work_percent(f, fd) : 0);
    g->tickets = f->town.ticket_day == (int32_t)day - 1 || f->town.ticket_day == (int32_t)day ? f->town.ticket_last : 0;
    if (f->contest.week == orders_week(t)) g->contest_res = f->contest.res;
    g->contest_new = d.wday == 1;
    g->birthday = story_is_birthday(f, &d);
    g->title = story_title_name(f, fd, LANG_IT) ? f->story.title : -1;

    uint32_t s = sim_day_seed(d.year, d.month, d.day, SALT_GAZETTE);
    if (fd->tip_count) g->tip = (int)(s % fd->tip_count);
    s = s * 1103515245u + 12345u;
    unsigned workers = 0;
    for (unsigned i = 0; i < f->mon_count; i++) workers += !farm_mon_is_egg(&f->mons[i]);
    if (fd->news_count && workers) {
        g->news = (int)((s >> 8) % fd->news_count);
        unsigned pick = (s >> 3) % workers;
        for (unsigned i = 0; i < f->mon_count; i++) {
            if (farm_mon_is_egg(&f->mons[i])) continue;
            if (!pick--) {
                g->news_mon = f->mons[i].id;
                break;
            }
        }
    }
}

bool gazette_news_text(const farm *f, const farmdata *fd, const gazette *g, fd_lang lang, char *out, size_t size) {
    if (!size) return false;
    out[0] = '\0';
    if (g->news < 0 || (unsigned)g->news >= fd->news_count) return false;
    int m = farm_mon_find(f, g->news_mon);
    const char *name = m >= 0 ? f->mons[m].nickname : "?";
    const char *src = fd->news[g->news].text[lang];
    const char *ph = strstr(src, "{nome}");
    if (!ph) snprintf(out, size, "%s", src);
    else snprintf(out, size, "%.*s%s%s", (int)(ph - src), src, name, ph + 6);
    return true;
}
