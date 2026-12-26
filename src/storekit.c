// StoreKit without a store. The CUSTOM SHOP needs the network, which the port reports as missing (misc.c, Reachability), so
// the game shows its own "NETWORK OFFLINE" screen. These classes only make sure that a request made anyway ends as a failure,
// as on an iPhone without a connection: nothing is sold, given or restored here. What save.dat holds is left as it is.
// Also a minimal NSNumberFormatter.
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include "objc.h"
static Class_t *getcls(const char *n) { Class_t *c = objc_getClass(n); return c ? c : objc_class_new(n, g_cls_NSObject, 4); }
typedef struct { Class_t *isa; id delegate; } Request;
typedef struct { Class_t *isa; id ident; } Payment;
typedef struct { Class_t *isa; id obs; } Queue;
typedef struct { Class_t *isa; int style; char sep[8]; int gsize, use_sep; } Fmt;
static id str(const char *s) { return objc_autorelease_(nsstring_from_cstr(s)); }
IMPL static id Req_init(Request *r, SEL c, id ids) { return (id)r; }
IMPL static void Req_setDelegate(Request *r, SEL c, id d) { r->delegate = d; }
IMPL static id Req_delegate(Request *r, SEL c) { return r->delegate; }
IMPL static void Req_fail(Request *r, SEL c, id unused) {
  SEL s = sel_registerName("request:didFailWithError:");
  if (r->delegate && class_responds(r->delegate->isa, s)) MSG(r->delegate, "request:didFailWithError:", (id)r, (id)NULL);
}
IMPL static void Req_start(Request *r, SEL c) { dslog("store: product request -> no connection"); runloop_post((id)r, sel_registerName("__vitaFail:"), NULL); }
IMPL static void Req_cancel(Request *r, SEL c) { r->delegate = NULL; }
IMPL static id Pay_with(Class_t *cl, SEL c, id ident) { Payment *p = (Payment *)objc_alloc(cl, 0); p->ident = MSG(ident, "copy"); return objc_autorelease_((id)p); }
IMPL static id Pay_ident(Payment *p, SEL c) { return p->ident; }
static Queue *g_queue;
IMPL static id Q_default(Class_t *cl, SEL c) { if (!g_queue) g_queue = (Queue *)objc_alloc(cl, 0); return (id)g_queue; }
IMPL static int Q_can(Class_t *cl, SEL c) { return 0; }
IMPL static void Q_addObs(Queue *q, SEL c, id o) { q->obs = o; }
IMPL static void Q_remObs(Queue *q, SEL c, id o) { if (q->obs == o) q->obs = NULL; }
IMPL static void Q_add(Queue *q, SEL c, id payment) { dslog("store: payment ignored (no store)"); }
IMPL static void Q_finish(Queue *q, SEL c, id t) {}
IMPL static void Q_restoreFail(Queue *q, SEL c, id unused) {
  if (q->obs && class_responds(q->obs->isa, sel_registerName("paymentQueue:restoreCompletedTransactionsFailedWithError:")))
    MSG(q->obs, "paymentQueue:restoreCompletedTransactionsFailedWithError:", (id)q, (id)NULL);
}
IMPL static void Q_restore(Queue *q, SEL c) { dslog("store: restore -> no connection"); runloop_post((id)q, sel_registerName("__vitaRestoreFail:"), NULL); }
IMPL static id Q_transactions(Queue *q, SEL c) { return MSG((id)objc_getClass("NSArray"), "array"); }

// ---- minimal NSNumberFormatter (scores) ----
IMPL static id Fmt_init(Fmt *f, SEL c) { return (id)f; }
IMPL static void Fmt_setStyle(Fmt *f, SEL c, int s) { f->style = s; }
IMPL static void Fmt_nop(Fmt *f, SEL c, id x) {}
IMPL static id Fmt_string(Fmt *f, SEL c, id num) {
  long long v = num ? (long long)MSG(num, "longLongValue") : 0; char b[48]; snprintf(b, sizeof b, "%lld", v);
  int grp = f->use_sep || f->sep[0] || f->style == 1 || f->style == 2; int gs = f->gsize > 0 ? f->gsize : 3;
  if (!grp) return str(b);
  const char *sp = f->sep[0] ? f->sep : ","; char o[96]; int n = 0, neg = b[0] == '-', len = strlen(b) - neg;
  if (neg) o[n++] = '-';
  for (int i = 0; i < len; i++) {
    o[n++] = b[neg + i];
    int rest = len - 1 - i;
    if (rest > 0 && rest % gs == 0) for (const char *q = sp; *q && n < 90; q++) o[n++] = *q;
  }
  o[n] = 0; return str(o);
}
IMPL static void Fmt_setSep(Fmt *f, SEL c, id s) { const char *u = s ? nsstring_utf8(s) : ""; snprintf(f->sep, sizeof f->sep, "%s", u ? u : ""); }
IMPL static void Fmt_setGSize(Fmt *f, SEL c, int n) { f->gsize = n; }
IMPL static void Fmt_setUseSep(Fmt *f, SEL c, int u) { f->use_sep = u; }

void storekit_init(void) {
  extern void class_set_instance_size(Class_t *, uint32_t);
  Class_t *R = getcls("SKProductsRequest"), *P = getcls("SKPayment"), *Q = getcls("SKPaymentQueue"), *F = getcls("NSNumberFormatter");
  class_set_instance_size(R, sizeof(Request)); class_set_instance_size(P, sizeof(Payment));
  class_set_instance_size(Q, sizeof(Queue)); class_set_instance_size(F, sizeof(Fmt));
  class_add(R, "initWithProductIdentifiers:", Req_init); class_add(R, "setDelegate:", Req_setDelegate); class_add(R, "delegate", Req_delegate);
  class_add(R, "start", Req_start); class_add(R, "cancel", Req_cancel); class_add(R, "__vitaFail:", Req_fail);
  class_add_meta(P, "paymentWithProductIdentifier:", Pay_with); class_add(P, "productIdentifier", Pay_ident);
  class_add_meta(Q, "defaultQueue", Q_default); class_add_meta(Q, "canMakePayments", Q_can);
  class_add(Q, "addTransactionObserver:", Q_addObs); class_add(Q, "removeTransactionObserver:", Q_remObs);
  class_add(Q, "addPayment:", Q_add); class_add(Q, "finishTransaction:", Q_finish); class_add(Q, "transactions", Q_transactions);
  class_add(Q, "restoreCompletedTransactions", Q_restore); class_add(Q, "__vitaRestoreFail:", Q_restoreFail);
  class_add(F, "init", Fmt_init); class_add(F, "setNumberStyle:", Fmt_setStyle);
  class_add(F, "setFormatterBehavior:", Fmt_nop); class_add(F, "setLocale:", Fmt_nop);
  class_add(F, "stringFromNumber:", Fmt_string); class_add(F, "stringForObjectValue:", Fmt_string);
  class_add(F, "setGroupingSeparator:", Fmt_setSep); class_add(F, "setGroupingSize:", Fmt_setGSize);
  class_add(F, "setUsesGroupingSeparator:", Fmt_setUseSep);
}
