/*
  search2 : 素因数分解表から円周率の arctan 関係式 (Machin-like formula) を探索する
  License: GNU General Public License v2.0 or later (SPDX-License-Identifier: GPL-2.0-or-later)
  作者: 松元隆二 (matsumoto.ryuji959(AT)mail.kyutech.jp)
  初版作成: 2026年12月18日 (JST)
  last updated : 2026年12月19日 (JST)

  [ClaudeCode加筆] 本ファイルは全体を ClaudeCode が作成した。
*/
#include "search.h"

#include <algorithm>
#include <cmath>
#include <cstring>

// ===========================================================================
// 共有データ
// ===========================================================================
void SearchShared::init(const TermTable &t, const PrimeTable &p, int d)
{
  tt = &t;
  pt = &p;
  depth = d;
  np = (uint32_t)p.size();
  singles.clear();
  single_cnt.assign(np, 0);
  pair_off.assign(np + 1, 0);
  pair_d.clear();
  pair_cnt.clear();
  // 素数1個の項と素数2個の項を数える (並べ替えた表では最小の素数ごとにまとまっている)
  std::vector<uint32_t> pc_min; // 素数2個の項の (最小の素数) の並び
  for(size_t i = 0; i < t.n; i++)
    {
      uint32_t q = t.pr[t.off[i]];
      if(t.len(i) == 1)
        {
          single_cnt[q]++;
          if(!singles.empty() && singles.back().first == q)
            singles.back().second++;
          else
            singles.push_back({q, 1});
        }
      else if(t.len(i) == 2)
        {
          uint32_t r = t.pr[t.off[i] + 1];
          if(!pair_d.empty() && pc_min.back() == q && pair_d.back() == r)
            pair_cnt.back()++;
          else
            {
              pc_min.push_back(q);
              pair_d.push_back(r);
              pair_cnt.push_back(1);
            }
        }
    }
  for(uint32_t q : pc_min)
    pair_off[q + 1]++;
  for(uint32_t q = 0; q < np; q++)
    pair_off[q + 1] += pair_off[q];
  max_pair.assign(np, 0);
  for(uint32_t q = 0; q < np; q++)
    for(uint64_t i = pair_off[q]; i < pair_off[q + 1]; i++)
      max_pair[q] = std::max(max_pair[q], pair_cnt[i]);
  // root_start[q]: 最小の素数の番号が q 以上の最初の項
  root_start.assign(np + 1, t.n);
  for(size_t i = t.n; i-- > 0;)
    root_start[t.pr[t.off[i]]] = i;
  for(uint32_t q = np; q-- > 0;)
    root_start[q] = std::min(root_start[q], root_start[q + 1]);
}

Searcher::Searcher(const SearchShared &a_sh, SearchStats &a_st, FILE *a_out, Logger &a_log)
  : sh(a_sh), tt(*a_sh.tt), st(a_st), out(a_out), log(a_log), S(a_sh.depth), nodes(a_sh.depth + 1),
    ptrs(a_sh.depth + 1), nxts(a_sh.depth + 1), cands(a_sh.depth + 1)
{
}

// ===========================================================================
// 素数の組み合わせの探索
// ===========================================================================
Searcher::Node Searcher::make_node(uint64_t lo, uint64_t hi, uint32_t L, uint32_t mask) const
{
  Node n;
  n.lo = lo;
  n.hi = hi;
  n.L = L;
  n.mask = mask;
  n.mid = tt.lower_key(lo, hi, L, 0);
  n.gt = n.mid;
  n.p1 = n.p2 = hi;
  if(n.mid < hi)
    {
      n.p1 = tt.lower_key(n.mid, hi, L, tt.key(hi - 1, L));
      n.p2 = (n.p1 > n.mid) ? tt.lower_key(n.mid, n.p1, L, tt.key(n.p1 - 1, L)) : n.p1;
    }
  return n;
}

// nodes[d+1] = nodes[d] と、その各ノードの子 p (部分集合 ∪ {p})。gt も p に合わせる。
void Searcher::extend(int d, uint32_t p)
{
  pre[d] = p;
  std::vector<Node> &dst = nodes[d + 1];
  const std::vector<Node> &src = nodes[d];
  dst.clear();
  for(const Node &n : src)
    {
      uint64_t a = tt.lower_key(n.mid, n.hi, n.L, p);
      uint64_t b = a;
      if(a < n.hi && tt.key(a, n.L) == p)
        b = tt.lower_key(a, n.hi, n.L, (int64_t)p + 1);
      dst.push_back(n);
      dst.back().gt = b;
      if(b > a)
        dst.push_back(make_node(a, b, n.L + 1, n.mask | (1u << d)));
    }
}

/*
  先頭 d 個の素数 Q = pre[0..d-1] (最後の素数 qd) の組み合わせが、まだ見込みがあるか調べる。

  最終的な組み合わせ P (Q に qd より大きい素数を加えたもの) で、Q の各素数 q は
  「P の部分集合だけを素因数に持つ項」の2個以上に現れなければならない。そういう項 T は
    T ∩ [0..qd] = A ⊆ Q (q ∈ A) で、T は A で終わる (inside) か、
    A の次の素数が qd より大きい (pending, その素数を m_T とする)
  のどちらか。inside + pending < 2 なら見込みが無い。
  (各ノードの gt は「key > qd となる最初の位置」で、pending は [gt, hi) の項)

  inside < 2 の素数 q については、次に加える素数 p は m_T >= p となる pending の項が
  (2 - inside) 個以上残る範囲でなければならない。その上限を U に返す。
  各ノードの pending の m_T は大きい方から2種類 (位置 p1, p2) だけ見れば十分
  (need <= 2 なので)。

  d == S のときは、全ての素数で inside >= 2 かを調べる。
*/
bool Searcher::evaluate(int d, uint32_t &U)
{
  st.add(st.states);
  U = sh.np - 1;
  if(d == 0)
    return true;
  uint64_t inside[MAX_DEPTH] = {0}, pend[MAX_DEPTH] = {0};
  for(const Node &n : nodes[d])
    {
      if(n.mask == 0)
        continue;
      uint64_t ended = n.mid - n.lo;
      uint64_t cont = n.hi - n.gt;
      for(uint32_t m = n.mask; m; m &= m - 1)
        {
          int j = __builtin_ctz(m);
          inside[j] += ended;
          pend[j] += cont;
        }
    }
  uint32_t needy = 0;
  for(int j = 0; j < d; j++)
    {
      if(inside[j] < 2)
        {
          if(d == S || inside[j] + pend[j] < 2)
            return false;
          needy |= 1u << j;
        }
    }
  if(d == S || needy == 0)
    return true;

  // 上限 U: 各 needy な素数 j について、m_T >= v となる pending の項が need 個以上ある最大の v
  for(uint32_t nm = needy; nm; nm &= nm - 1)
    {
      int j = __builtin_ctz(nm);
      uint64_t need = 2 - inside[j];
      std::vector<std::pair<int64_t, uint64_t>> &topv = scratch;
      topv.clear();
      for(const Node &n : nodes[d])
        {
          if(!(n.mask & (1u << j)) || n.gt >= n.hi)
            continue;
          topv.push_back({tt.key(n.p1, n.L), n.hi - n.p1});
          if(n.p2 < n.p1 && n.p2 >= n.gt)
            topv.push_back({tt.key(n.p2, n.L), n.p1 - n.p2});
        }
      std::sort(topv.begin(), topv.end(), [](auto &x, auto &y) { return x.first > y.first; });
      uint64_t acc = 0;
      int64_t uj = -1;
      for(auto &kc : topv)
        {
          acc += kc.second;
          if(acc >= need)
            {
              uj = kc.first;
              break;
            }
        }
      if(uj < 0)
        return false;
      if((uint32_t)uj < U)
        U = (uint32_t)uj;
    }
  return true;
}

/*
  [d == S-2 のときの軽い事前判定]
  素数 c (= p) を加えた後、最後に加える素数 d で P = Q ∪ {c, d} が完成する。
  c は「P の部分集合だけを素因数に持つ項」の2個以上に現れる必要がある。
  c を含む項は、ノード A (Q の部分集合) の子 c の区間 [ptr, nxt) にあり、
    - A∪{c} で終わる項 (inside_c)
    - A∪{c, d} で終わる項 (d ごとに数える)
  だけが使える。inside_c < 2 なら、(2 - inside_c) 個以上の項がある d が無ければ
  c は見込みが無い (ノードを作らずに飛ばす)。根の子 c の分は事前に数えた
  single_cnt (項 {c}) と pair (項 {c, d}) を使う。
  ここで落ちる c は last_level() でも必ず候補が無くなるので、結果は変わらない。
  (U は次の素数 c の上限であり、最後の素数 d の上限ではないので d には使わない)
*/
bool Searcher::last_possible(int d, int64_t c)
{
  const std::vector<Node> &src = nodes[d];
  const std::vector<uint64_t> &ptr = ptrs[d], &nxt = nxts[d];
  uint64_t inside = 0;
  for(size_t k = 0; k < src.size(); k++)
    {
      if(nxt[k] == ptr[k])
        continue;
      if(src[k].mask == 0)
        inside += sh.single_cnt[c];
      else
        inside += tt.lower_key_gallop(ptr[k], nxt[k], src[k].L + 1, 0) - ptr[k];
    }
  if(inside >= 2)
    return true;
  const uint64_t need = 2 - inside;
  std::vector<std::pair<uint32_t, uint64_t>> &cand = cands[d];
  cand.clear();
  for(size_t k = 0; k < src.size(); k++)
    {
      if(nxt[k] == ptr[k])
        continue;
      if(src[k].mask == 0)
        {
          for(uint64_t i = sh.pair_off[c]; i < sh.pair_off[c + 1]; i++)
            {
              if(sh.pair_cnt[i] >= need)
                return true;
              cand.push_back({sh.pair_d[i], sh.pair_cnt[i]});
            }
          continue;
        }
      const uint32_t L1 = src[k].L + 1;
      uint64_t a = tt.lower_key_gallop(ptr[k], nxt[k], L1, 0);
      while(a < nxt[k])
        {
          int64_t kk = tt.key(a, L1);
          uint64_t b = tt.lower_key_gallop(a, nxt[k], L1, kk + 1);
          uint64_t ended = tt.lower_key_gallop(a, b, L1 + 1, 0) - a;
          if(ended >= need)
            return true;
          if(ended > 0)
            cand.push_back({(uint32_t)kk, ended});
          a = b;
        }
    }
  if(cand.size() < 2)
    return false;
  std::sort(cand.begin(), cand.end());
  for(size_t i = 0; i < cand.size();)
    {
      uint32_t q = cand[i].first;
      uint64_t cnt = 0;
      for(; i < cand.size() && cand[i].first == q; i++)
        cnt += cand[i].second;
      if(cnt >= need)
        return true;
    }
  return false;
}

// 親スレッドがこの長さの組み合わせを JOB として渡すか
bool Searcher::should_emit(int len) const
{
  if(!emit)
    return false;
  if(len == emit_max)
    return true;
  // 先頭の小さい素数の組み合わせは重いので、もう1個素数を決めてから渡す
  return len == emit_min && pre[len - 1] >= split_index;
}

/*
  次の素数 p を選ぶ (最後の素数以外)。
  p を含む項は、Q の部分集合 A のノードの子 p の区間にある。各ノードについて
  「key >= p となる最初の位置」ptr を持ち、p の昇順に進めながら子を求める
  (二分探索をノードの子ごとに1回だけで済ませる。根の子は root_start で求める)。
  子の項の合計が2個未満の p は見込みが無い。
*/
void Searcher::dfs(int d, uint32_t U)
{
  if(d == S - 1)
    {
      last_level(d, U);
      return;
    }
  if(sh.np < (uint32_t)(S - d))
    return;
  int64_t lo_p = (d == 0) ? 0 : (int64_t)pre[d - 1] + 1;
  // [ClaudeCode加筆] 2026/12/19 再スタート: 先頭 d 個が gen_start と等しいなら、p < gen_start[d] の枝は作らない
  // (p の下限を上げるだけ。子スレッドの探索のループには手を入れない)
  if(emit && (size_t)d < gen_start.size() && std::equal(pre, pre + d, gen_start.begin()))
    lo_p = std::max<int64_t>(lo_p, gen_start[d]);
  // 残り S-d-1 個の素数を p より後に選べること
  const int64_t hi_p = std::min<int64_t>(U, (int64_t)sh.np - (S - d));
  const std::vector<Node> &src = nodes[d];
  const size_t nn = src.size();
  std::vector<uint64_t> &ptr = ptrs[d];
  std::vector<uint64_t> &nxt = nxts[d];
  ptr.resize(nn);
  nxt.resize(nn);
  for(size_t k = 0; k < nn; k++)
    ptr[k] = tt.lower_key(src[k].mid, src[k].hi, src[k].L, lo_p);
  // 根 (src[0], 空集合) の子 p は「最小の素数が p の項」で、区間は root_start で分かる
  for(int64_t p = lo_p; p <= hi_p; p++)
    {
      uint64_t total = 0, nonroot = 0;
      for(size_t k = 0; k < nn; k++)
        {
          if(src[k].mask == 0)
            {
              ptr[k] = sh.root_start[p];
              nxt[k] = sh.root_start[p + 1];
              total += nxt[k] - ptr[k];
              continue;
            }
          nxt[k] = ptr[k];
          if(ptr[k] < src[k].hi && tt.key(ptr[k], src[k].L) == p)
            {
              nxt[k] = tt.lower_key_gallop(ptr[k], src[k].hi, src[k].L, p + 1);
              nonroot += nxt[k] - ptr[k];
            }
        }
      total += nonroot;
      // d == S-2: 根の子 p から使えるのは項 {p} と 1種類の d についての項 {p, d} だけ
      if(d == S - 2 && sh.single_cnt[p] + sh.max_pair[p] + nonroot < 2)
        total = 0;
      if(total >= 2 && (d != S - 2 || last_possible(d, p)))
        {
          pre[d] = (uint32_t)p;
          std::vector<Node> &dst = nodes[d + 1];
          dst.clear();
          for(size_t k = 0; k < nn; k++)
            {
              dst.push_back(src[k]);
              dst.back().gt = nxt[k];
              if(nxt[k] > ptr[k])
                dst.push_back(make_node(ptr[k], nxt[k], src[k].L + 1, src[k].mask | (1u << d)));
            }
          uint32_t U2;
          if(evaluate(d + 1, U2))
            {
              if(should_emit(d + 1))
                (*emit)(pre, d + 1);
              else
                dfs(d + 1, U2);
            }
        }
      for(size_t k = 0; k < nn; k++)
        ptr[k] = nxt[k];
    }
}

/*
  最後の素数 p の選択。P = Q ∪ {p} の部分集合だけを素因数に持ち p を含む項が
  2個以上必要。そういう項は Q の部分集合 A のノードの子 p で終わる項である。

  Q の中に、Q の部分集合だけからなる項 (inside) が2個未満の素数 j があれば、
  j を含むノードの子 p で終わる項が (2 - inside) 個以上必要なので、
  j を含むノードの子だけを走査して候補を作る (j は走査量が最小のものを選ぶ)。
  そういう j が無ければ、全てのノードの子 (p の範囲 (qd, U]) と、
  素数1個だけの項 (根の子, 事前に作った singles) を数える。
  候補ごとに extend() と evaluate() で全ての素数が2個以上の項に現れるか確かめる。
*/
void Searcher::last_level(int d, uint32_t U)
{
  int64_t lo_p = (d == 0) ? 0 : (int64_t)pre[d - 1] + 1;
  // [ClaudeCode加筆] 2026/12/19 再スタート (dfs() と同じ)。d > 0 の候補は n.gt から作るので、下で取り除く
  int64_t skip_below = -1;
  if(emit && (size_t)d < gen_start.size() && std::equal(pre, pre + d, gen_start.begin()))
    {
      skip_below = gen_start[d];
      lo_p = std::max<int64_t>(lo_p, skip_below);
    }
  std::vector<std::pair<uint32_t, uint64_t>> &cand = cands[d];
  cand.clear();

  uint64_t inside[MAX_DEPTH] = {0}, work[MAX_DEPTH] = {0};
  for(const Node &n : nodes[d])
    for(uint32_t m = n.mask; m; m &= m - 1)
      {
        int j = __builtin_ctz(m);
        inside[j] += n.mid - n.lo;
        work[j] += n.hi - n.gt;
      }
  int jsel = -1;
  for(int j = 0; j < d; j++)
    if(inside[j] < 2 && (jsel < 0 || work[j] < work[jsel]))
      jsel = j;
  const uint32_t jmask = (jsel >= 0) ? (1u << jsel) : 0;
  const uint64_t need = (jsel >= 0) ? 2 - inside[jsel] : 2;

  if(jsel < 0)
    {
      auto it =
        std::lower_bound(sh.singles.begin(), sh.singles.end(), std::pair<uint32_t, uint32_t>((uint32_t)lo_p, 0));
      for(; it != sh.singles.end() && it->first <= U; ++it)
        cand.push_back({it->first, it->second});
    }
  for(const Node &n : nodes[d])
    {
      if(n.mask == 0 || (jmask && !(n.mask & jmask)))
        continue;
      uint64_t a = (d > 0) ? n.gt : tt.lower_key(n.mid, n.hi, n.L, lo_p);
      while(a < n.hi)
        {
          int64_t k = tt.key(a, n.L);
          if(k > (int64_t)U)
            break;
          uint64_t b = tt.lower_key_gallop(a, n.hi, n.L, k + 1);
          uint64_t ended = tt.lower_key_gallop(a, b, n.L + 1, 0) - a;
          if(ended > 0)
            cand.push_back({(uint32_t)k, ended});
          a = b;
        }
    }
  std::sort(cand.begin(), cand.end());
  if(skip_below > 0) // [ClaudeCode加筆] 2026/12/19
    cand.erase(cand.begin(), std::lower_bound(cand.begin(), cand.end(),
                                              std::pair<uint32_t, uint64_t>((uint32_t)skip_below, 0)));
  for(size_t i = 0; i < cand.size();)
    {
      uint32_t p = cand[i].first;
      uint64_t c = 0;
      for(; i < cand.size() && cand[i].first == p; i++)
        c += cand[i].second;
      if(c < need)
        continue;
      extend(d, p);
      uint32_t U2;
      if(!evaluate(d + 1, U2))
        continue;
      if(emit)
        (*emit)(pre, d + 1);
      else
        leaf();
    }
}

void Searcher::generate(int a_emit_min, int a_emit_max, uint32_t a_split_index, const EmitFunc &a_emit,
                        const std::vector<uint32_t> &start)
{
  gen_start = start; // [ClaudeCode加筆] 2026/12/19
  emit_min = a_emit_min;
  emit_max = a_emit_max;
  split_index = a_split_index;
  emit = &a_emit;
  nodes[0].clear();
  nodes[0].push_back(make_node(0, tt.n, 0, 0));
  if(S >= 1 && tt.n > 0)
    dfs(0, sh.np - 1);
  emit = nullptr;
}

void Searcher::run_prefix(const uint32_t *p, int L)
{
  emit = nullptr;
  nodes[0].clear();
  nodes[0].push_back(make_node(0, tt.n, 0, 0));
  for(int d = 0; d < L; d++)
    extend(d, p[d]);
  uint32_t U;
  if(evaluate(L, U))
    {
      if(L == S)
        leaf();
      else
        dfs(L, U);
    }
  st.add(st.prefixes);
}

// ===========================================================================
// サーキット (関係式) の探索
// ===========================================================================

/*
  組み合わせ P の部分集合だけを素因数に持つ項を集め、項の集合を番号の昇順に作る。
  途中の集合が (2^61-1 を法として) 一次独立なら続け、一次従属になったら
  その集合を候補として check_candidate() で調べる (それ以上は大きくしない。
  一次従属な集合を含む集合はサーキットではないため)。
  各サーキットは「最後の項を除いた集合」が一次独立なので、ちょうど1回候補になる。
*/
void Searcher::leaf()
{
  st.add(st.leaves);
  c_tid.clear();
  c_mask.clear();
  c_order.clear();
  for(const Node &n : nodes[S])
    {
      if(n.mask == 0)
        continue;
      for(uint64_t t = n.lo; t < n.mid; t++)
        c_order.push_back({t, n.mask});
    }
  // x/u の昇順に並べる (関係式の項をこの順で出力するため)
  std::sort(c_order.begin(), c_order.end(), [&](const std::pair<uint64_t, uint32_t> &a,
                                                const std::pair<uint64_t, uint32_t> &b) {
    return cmp_mul_u128(tt.x[a.first], tt.u[b.first], tt.x[b.first], tt.u[a.first]) < 0;
  });
  for(auto &o : c_order)
    {
      c_tid.push_back(o.first);
      c_mask.push_back(o.second);
    }
  c_m = (int)c_tid.size();
  c_vec.assign((size_t)c_m * S, 0);
  c_vecm.assign((size_t)c_m * S, 0);
  c_suffix.assign(c_m + 1, 0);
  for(int i = 0; i < c_m; i++)
    {
      uint64_t o = tt.off[c_tid[i]];
      int k = 0;
      for(uint32_t m = c_mask[i]; m; m &= m - 1, k++)
        {
          int s = __builtin_ctz(m);
          c_vec[(size_t)i * S + s] = tt.ex[o + k];
          c_vecm[(size_t)i * S + s] = to_mod61(tt.ex[o + k]);
        }
    }
  for(int i = c_m - 1; i >= 0; i--)
    c_suffix[i] = c_suffix[i + 1] | c_mask[i];
  // [ClaudeCode加筆] 2026/12/19 -l: 項の評価値 (x/u の昇順なので評価値は降順)
  if(sh.cost_limit < HUGE_VAL)
    {
      c_cost.resize(c_m);
      for(int i = 0; i < c_m; i++)
        c_cost[i] = term_cost(tt.x[c_tid[i]], tt.u[c_tid[i]]);
    }
  c_all = (S == 32) ? 0xFFFFFFFFu : ((1u << S) - 1);
  cdfs(0, 0, 0, 0, 0);
}

// c1: 集合の項の素数の OR, c2: 2個以上の項に現れた素数
// cost: 集合の項の評価値の和 (-l のときだけ使う) [ClaudeCode加筆] 2026/12/19
void Searcher::cdfs(int start, int size, uint32_t c1, uint32_t c2, long double cost)
{
  const bool limited = sh.cost_limit < HUGE_VAL; // [ClaudeCode加筆] 2026/12/19
  uint64_t v[MAX_DEPTH];
  for(int i = start; i < c_m; i++)
    {
      // 2回未満しか現れていない素数を、残りの項で補えなければ打ち切る
      if((c_all & ~c2) & ~c_suffix[i])
        return;
      // [ClaudeCode加筆] 2026/12/19 -l: 評価値の和が上限以上になる集合は調べない (旧プログラムと同じく
      // 和 >= 上限で打ち切る)。それを含む集合も上限以上なので、この項を加えた枝は全て捨ててよい。
      // 後の項ほど評価値が小さいので return ではなく continue。
      long double ncost = 0;
      if(limited)
        {
          ncost = cost + c_cost[i];
          if(ncost >= (long double)sh.cost_limit)
            continue;
        }
      uint32_t mi = c_mask[i];
      uint32_t n1 = c1 | mi, n2 = c2 | (c1 & mi);
      memcpy(v, &c_vecm[(size_t)i * S], sizeof(uint64_t) * S);
      // 基底の行 r (ピボット値 pr) で消去: v = v*pr - f*row (逆元を使わない)
      for(int r = 0; r < size; r++)
        {
          uint64_t f = v[c_piv[r]];
          if(f == 0)
            continue;
          uint64_t pr = c_rows[r][c_piv[r]];
          for(int s = 0; s < S; s++)
            v[s] = submod61(mulmod61(v[s], pr), mulmod61(f, c_rows[r][s]));
        }
      int piv = -1;
      for(int s = 0; s < S; s++)
        if(v[s])
          {
            piv = s;
            break;
          }
      c_set[size] = i;
      if(piv < 0)
        {
          // 一次従属: 項の素数が P 全体で、全て2回以上現れるときだけ候補
          if(n1 == c_all && n2 == c_all)
            check_candidate(size + 1);
          continue;
        }
      if(size + 1 > S)
        continue; // 起こらない (階数は S 以下)
      memcpy(c_rows[size], v, sizeof(uint64_t) * S);
      c_piv[size] = piv;
      cdfs(i + 1, size + 1, n1, n2, ncost);
    }
}

namespace
{

inline bool mul_ok(s128 a, s128 b, s128 &r) { return !__builtin_mul_overflow(a, b, &r); }

s128 abs128(s128 v) { return v < 0 ? -v : v; }

s128 gcd128(s128 a, s128 b)
{
  a = abs128(a);
  b = abs128(b);
  while(b)
    {
      s128 t = a % b;
      a = b;
      b = t;
    }
  return a;
}

} // namespace

/*
  c_set[0..m-1] の項 (最後の1個を除いて一次独立) の一次従属の係数を整数で求める。
  行列 A (S 行 x m 列, 列 j が項 c_set[j] の符号付き指数ベクトル) を、整数のまま
  ガウス・ジョルダン消去する (各行は成分の gcd で割って小さく保つ)。
  最初の m-1 列は一次独立なので、列 0..m-2 の全てにピボットがあり、
    A[i][i] * c_i + A[i][m-1] * c_{m-1} = 0  (i = 0..m-2)
  となる。c_{m-1} = lcm(A[i][i]) とすれば c_i = -A[i][m-1] * c_{m-1} / A[i][i]。
  係数が全て0でなければサーキット。最後に元のベクトルで Σ c_j v_j = 0 を検算する。
*/
void Searcher::check_candidate(int m)
{
  const int r = m - 1;
  s128 a[MAX_DEPTH][MAX_DEPTH + 2];
  for(int s = 0; s < S; s++)
    for(int j = 0; j < m; j++)
      a[s][j] = c_vec[(size_t)c_set[j] * S + s];
  auto overflow = [&]() {
    st.add(st.warnings);
    log.log("WARNING: integer overflow while solving a candidate (skipped)");
  };
  for(int k = 0; k < r; k++)
    {
      int pr = k;
      while(pr < S && a[pr][k] == 0)
        pr++;
      if(pr == S)
        {
          st.add(st.warnings);
          log.log("WARNING: rank deficiency in a candidate (skipped)");
          return;
        }
      if(pr != k)
        for(int j = 0; j < m; j++)
          std::swap(a[k][j], a[pr][j]);
      for(int i = 0; i < S; i++)
        {
          if(i == k || a[i][k] == 0)
            continue;
          s128 f = a[i][k], p = a[k][k];
          s128 g = 0;
          for(int j = 0; j < m; j++)
            {
              s128 t1, t2;
              if(!mul_ok(a[i][j], p, t1) || !mul_ok(a[k][j], f, t2) || __builtin_sub_overflow(t1, t2, &a[i][j]))
                return overflow();
              g = gcd128(g, a[i][j]);
            }
          if(g > 1)
            for(int j = 0; j < m; j++)
              a[i][j] /= g;
        }
    }
  s128 c[MAX_DEPTH + 2];
  s128 lcm = 1;
  for(int i = 0; i < r; i++)
    {
      s128 d = abs128(a[i][i]);
      s128 t;
      if(!mul_ok(lcm / gcd128(lcm, d), d, t))
        return overflow();
      lcm = t;
    }
  c[r] = lcm;
  for(int i = 0; i < r; i++)
    {
      if(a[i][r] == 0)
        return; // サーキットではない (より小さいサーキットを含む)
      if(!mul_ok(-a[i][r], lcm / a[i][i], c[i]))
        return overflow();
    }
  s128 g = 0;
  for(int j = 0; j < m; j++)
    g = gcd128(g, c[j]);
  for(int j = 0; j < m; j++)
    c[j] /= g;
  // 検算: Σ c_j v_j = 0 (全ての素数)
  for(int s = 0; s < S; s++)
    {
      s128 sum = 0;
      for(int j = 0; j < m; j++)
        {
          s128 t;
          if(!mul_ok(c[j], (s128)c_vec[(size_t)c_set[j] * S + s], t) || __builtin_add_overflow(sum, t, &sum))
            {
              st.add(st.warnings);
              log.log("WARNING: integer overflow while verifying a candidate (skipped)");
              return;
            }
        }
      if(sum != 0)
        {
          st.add(st.warnings);
          log.log("WARNING: verification failed for a candidate (skipped)");
          return;
        }
    }
  output_relation(c_set, c, m);
}

/*
  出力の書式 (旧プログラム AtanList と同じ):
    N, cost, wcost, min_x, k, +c1*a(u1/x1)+c2*a(u2/x2)..., [p1, p2, ...].
  N    : 項の数
  cost : Σ 5000*log(10)/log(x/u) (1万桁の計算に必要な級数の項数の総和の目安) を四捨五入
  wcost: cost のうち u > 1 の項を 1.5 倍したもの
  min_x: x/u の最小値を四捨五入
  k    : 左辺 kπ/4 の k
  項は x/u の昇順 (leaf() で項をその順に並べてあり、idx は昇順)。
  [ClaudeCode加筆] 2026/12/19 k=0 の関係式は -z のときだけ出力する。符号は先頭の項の係数が正になる向き
  (旧プログラムの -z2 と同じ)。
*/
void Searcher::output_relation(const int *idx, const s128 *c_in, int m)
{
  struct Item
  {
    u128 x, u;
    s128 c;
  };
  Item it[MAX_DEPTH + 2];
  for(int j = 0; j < m; j++)
    {
      uint64_t t = c_tid[idx[j]];
      it[j] = Item{tt.x[t], tt.u[t], c_in[j]};
    }

  const long double PI = acosl(-1.0L);
  long double s = 0;
  for(int j = 0; j < m; j++)
    s += (long double)it[j].c * atan2l(u128_to_ld(it[j].u), u128_to_ld(it[j].x));
  if(s < 0)
    {
      s = -s;
      for(int j = 0; j < m; j++)
        it[j].c = -it[j].c;
    }
  long double kf = s / (PI / 4);
  long double kr = roundl(kf);
  st.add(st.circuits);
  if(fabsl(kf - kr) > 1e-6L)
    {
      st.add(st.warnings);
      log.log("WARNING: k is not an integer (k=%.10Lf); relation skipped", kf);
      return;
    }
  long long k = (long long)kr;
  if(k == 0)
    {
      st.add(st.zero);
      if(!sh.show_zero) // [ClaudeCode加筆] 2026/12/19 -z
        return;
      if(it[0].c < 0) // [ClaudeCode加筆] 2026/12/19 先頭の係数を正にする
        for(int j = 0; j < m; j++)
          it[j].c = -it[j].c;
    }
  long double cost = 0, wcost = 0;
  for(int j = 0; j < m; j++)
    {
      long double lx = logl(u128_to_ld(it[j].x)) - logl(u128_to_ld(it[j].u));
      long double w = 5000.0L * logl(10.0L) / lx;
      cost += w;
      wcost += (it[j].u > 1) ? w * 1.5L : w;
    }
  // min_x = round(x/u) (x/u の最小は先頭)
  u128 q = it[0].x / it[0].u, rem = it[0].x % it[0].u;
  if(rem * 2 >= it[0].u)
    q++;

  line.clear();
  line += std::to_string(m);
  line += ", ";
  line += std::to_string((long long)llroundl(cost));
  line += ", ";
  line += std::to_string((long long)llroundl(wcost));
  line += ", ";
  line += u128_to_string(q);
  line += ", ";
  line += std::to_string(k);
  line += ", ";
  for(int j = 0; j < m; j++)
    {
      s128 cj = it[j].c;
      line += cj >= 0 ? "+" : "-";
      line += u128_to_string((u128)abs128(cj));
      line += "*a(";
      line += u128_to_string(it[j].u);
      line += "/";
      line += u128_to_string(it[j].x);
      line += ")";
    }
  line += "., [";
  for(int s = 0; s < S; s++)
    {
      if(s)
        line += ", ";
      line += std::to_string(sh.pt->v[pre[s]].p);
    }
  line += "].\n";
  fwrite(line.data(), 1, line.size(), out);
  if(k != 0) // [ClaudeCode加筆] 2026/12/19 formulas は k>=1 の数 (k=0 は zero に数えた)
    st.add(st.formulas);
}
