/-
  Kagero Phase 2 Minimal Formalization in Lean 4 (TASK-12)
  Toolchain: leanprover/lean4:v4.36.0
  Zero `sorry`, zero `admit`, zero custom axioms.
-/

namespace KageroPhase2

inductive Turn | atk | def
deriving DecidableEq, Repr

structure Game (Pos : Type) where
  turn : Pos → Turn
  succ : Pos → List Pos
  isMated : Pos → Bool

section PositionalAndHistory

variable {Pos : Type} (G : Game Pos)

/-- Positional d-ply winning predicate W_d^pos (DEF-04) -/
def WPos : Nat → Pos → Prop
  | 0, p => G.turn p = Turn.def ∧ G.isMated p = true
  | d + 1, p =>
      WPos d p ∨
      (G.turn p = Turn.atk ∧ ∃ q ∈ G.succ p, WPos d q) ∨
      (G.turn p = Turn.def ∧ ∀ q ∈ G.succ p, WPos d q)

/-- ContractB history-conditioned d-ply winning predicate W_d^(B) -/
def WHistB : Nat → Pos → List Pos → Prop
  | 0, p, hist => ¬(p ∈ hist) ∧ G.turn p = Turn.def ∧ G.isMated p = true
  | d + 1, p, hist =>
      WHistB d p hist ∨
      (¬(p ∈ hist) ∧
        ((G.turn p = Turn.atk ∧ ∃ q ∈ G.succ p, WHistB d q (p :: hist)) ∨
         (G.turn p = Turn.def ∧ ∀ q ∈ G.succ p, WHistB d q (p :: hist))))

/-- Monotonicity of WPos in ply bound d -/
theorem wpos_mono {d₁ d₂ : Nat} (h : d₁ ≤ d₂) {p : Pos} :
    WPos G d₁ p → WPos G d₂ p := by
  induction h with
  | refl => exact id
  | step _ ih => exact fun hp => Or.inl (ih hp)

/-- Soundness direction (History => Positional) holds for ALL histories (THM-02 / THM-REP-02) -/
theorem histB_implies_pos :
    ∀ d p hist, WHistB G d p hist → WPos G d p := by
  intro d
  induction d with
  | zero =>
      intro p hist h
      rcases h with ⟨_, ht, hm⟩
      exact ⟨ht, hm⟩
  | succ d ih =>
      intro p hist h
      rcases h with h0 | ⟨_, hstep⟩
      · exact Or.inl (ih p hist h0)
      · rcases hstep with ⟨hatk, q, hmem, hq⟩ | ⟨hdef, hall⟩
        · exact Or.inr (Or.inl ⟨hatk, q, hmem, ih q (p :: hist) hq⟩)
        · exact Or.inr (Or.inr ⟨hdef, fun q hmem => ih q (p :: hist) (hall q hmem)⟩)

/-- Helper invariant: if no ancestor in hist can win within d plies,
    then WPos G d p implies WHistB G d p hist. -/
theorem wpos_to_histB_inv :
    ∀ d p hist, (∀ q ∈ hist, ¬ WPos G d q) → WPos G d p → WHistB G d p hist := by
  intro d
  induction d with
  | zero =>
      intro p hist hno hp
      have hp_not_mem : ¬(p ∈ hist) := fun hmem => hno p hmem hp
      exact ⟨hp_not_mem, hp.1, hp.2⟩
  | succ d ih =>
      intro p hist hno hp
      have hp_not_mem : ¬(p ∈ hist) := fun hmem => hno p hmem hp
      have hno_d : ∀ q ∈ hist, ¬ WPos G d q := fun q hmem hq =>
        hno q hmem (Or.inl hq)
      by_cases hpd : WPos G d p
      · exact Or.inl (ih p hist hno_d hpd)
      · have hno_ext : ∀ q ∈ (p :: hist), ¬ WPos G d q := by
          intro q hmem
          rcases List.mem_cons.mp hmem with rfl | hmem_tail
          · exact hpd
          · exact hno_d q hmem_tail
        rcases hp with h0 | ⟨hatk, q, hmem, hq⟩ | ⟨hdef, hall⟩
        · exact absurd h0 hpd
        · exact Or.inr ⟨hp_not_mem, Or.inl ⟨hatk, q, hmem, ih q (p :: hist) hno_ext hq⟩⟩
        · exact Or.inr ⟨hp_not_mem, Or.inr ⟨hdef, fun q hmem => ih q (p :: hist) hno_ext (hall q hmem)⟩⟩

/-- Completeness direction at empty history (THM-02 / THM-REP-02) -/
theorem pos_implies_histB_empty :
    ∀ d p, WPos G d p → WHistB G d p [] := by
  intro d p hp
  exact wpos_to_histB_inv G d p [] (fun _ hmem => by simp at hmem) hp

/-- Root Equivalence Theorem at empty history (THM-02 / THM-REP-02) -/
theorem root_equiv_empty :
    ∀ d p, WPos G d p ↔ WHistB G d p [] := by
  intro d p
  exact ⟨pos_implies_histB_empty G d p, histB_implies_pos G d p []⟩

end PositionalAndHistory

section NoMateStrategyGraph

variable {Pos : Type} (G : Game Pos)

/-- Closed defender invariant set (DEF-07):
    - Every ATK position in S has all successors in S (including NO_CHECKS when succ = [])
    - Every DEF position in S is not mated and has at least one successor in S. -/
def IsClosedDefenderSet (S : Pos → Prop) : Prop :=
  ∀ p, S p →
    (G.turn p = Turn.atk ∧ ∀ q ∈ G.succ p, S q) ∨
    (G.turn p = Turn.def ∧ G.isMated p = false ∧ ∃ q ∈ G.succ p, S q)

/-- Soundness of Closed Defender Strategy Graph (THM-08) -/
theorem thm_08_nomate_soundness (S : Pos → Prop) (hS : IsClosedDefenderSet G S) :
    ∀ d p, S p → ¬ WPos G d p := by
  intro d
  induction d with
  | zero =>
      intro p hpS ⟨ht, hm⟩
      rcases hS p hpS with ⟨hatk, _⟩ | ⟨_, hm_false, _⟩
      · rw [hatk] at ht; cases ht
      · rw [hm_false] at hm; cases hm
  | succ d ih =>
      intro p hpS hpW
      rcases hpW with h0 | ⟨hatk, q, hmem, hq⟩ | ⟨hdef, hall⟩
      · exact ih p hpS h0
      · rcases hS p hpS with ⟨_, hallS⟩ | ⟨hdef, _, _⟩
        · exact ih q (hallS q hmem) hq
        · rw [hdef] at hatk; cases hatk
      · rcases hS p hpS with ⟨hatk, _⟩ | ⟨_, _, q, hmem, hqS⟩
        · rw [hatk] at hdef; cases hdef
        · exact ih q hqS (hall q hmem)

/-- History-conditioned soundness of Closed Defender Strategy Graph (THM-03(2) / THM-08) -/
theorem thm_08_nomate_hist_soundness (S : Pos → Prop) (hS : IsClosedDefenderSet G S) :
    ∀ d p hist, S p → ¬ WHistB G d p hist := by
  intro d p hist hpS hh
  exact thm_08_nomate_soundness G S hS d p hpS (histB_implies_pos G d p hist hh)

end NoMateStrategyGraph

section HandDominance

variable {Pos : Type} (G : Game Pos)

/-- Abstract hand-dominance preservation (LEM-02) -/
def Dominates (le : Pos → Pos → Prop) : Prop :=
  ∀ p p', le p p' →
    G.turn p = G.turn p' ∧
    (G.turn p = Turn.def → G.isMated p = true → G.isMated p' = true) ∧
    (G.turn p = Turn.atk → ∀ q ∈ G.succ p, ∃ q' ∈ G.succ p', le q q') ∧
    (G.turn p = Turn.def → ∀ q' ∈ G.succ p', ∃ q ∈ G.succ p, le q q')

/-- Positional Hand-Dominance Monotonicity (THM-05) -/
theorem thm_05_hand_dominance_pos (le : Pos → Pos → Prop) (hdom : Dominates G le) :
    ∀ d p p', le p p' → WPos G d p → WPos G d p' := by
  intro d
  induction d with
  | zero =>
      intro p p' hle ⟨ht, hm⟩
      rcases hdom p p' hle with ⟨hteq, hmate, _, _⟩
      exact ⟨hteq.symm.trans ht, hmate ht hm⟩
  | succ d ih =>
      intro p p' hle hpW
      rcases hpW with h0 | ⟨hatk, q, hmem, hq⟩ | ⟨hdef, hall⟩
      · exact Or.inl (ih p p' hle h0)
      · rcases hdom p p' hle with ⟨hteq, _, hatk_pres, _⟩
        rcases hatk_pres hatk q hmem with ⟨q', hmem', hle'⟩
        exact Or.inr (Or.inl ⟨hteq.symm.trans hatk, q', hmem', ih q q' hle' hq⟩)
      · rcases hdom p p' hle with ⟨hteq, _, _, hdef_rev⟩
        refine Or.inr (Or.inr ⟨hteq.symm.trans hdef, fun q' hmem' => ?_⟩)
        rcases hdef_rev hdef q' hmem' with ⟨q, hmem, hle'⟩
        exact ih q q' hle' (hall q hmem)

end HandDominance

section Counterexamples

/-- ExtDisjoint(A0) + NodeAcyclic without PosInjective is UNSOUND (THM-DAG-01) -/
theorem thm_dag_01_counterexample :
    ∃ (V : List Nat) (lab : Nat → String) (A0 : List String),
      (∀ v ∈ V, ¬(lab v ∈ A0)) ∧
      V.Nodup ∧
      ¬(V.map lab).Nodup := by
  refine ⟨[0, 1, 2, 3, 4], fun n => if n = 1 ∨ n = 3 then "q" else toString n, [], ?_, ?_, ?_⟩
  · intro v _; simp
  · decide
  · simp

/-- Explicit 6-node bipartite game for THM-01 (Mid-path MATE is path-dependent):
    Nodes: 0=p0(atk), 1=b(def), 2=c(def), 3=z(atk), 4=p(atk), 5=t(def, mated)
    Edges: p0->{b,c}, b->{p}, c->{z}, z->{p,t}, p->{c}, t->[]
    Path 1: [b, p0] at p=4 wins in 3 plies (4->2->3->5).
    Path 2: [z, c, p0] at p=4 cannot win for any d (unique move 4->2 hits c=2 in hist). -/
def ceGame : Game Nat where
  turn n := if n = 0 ∨ n = 3 ∨ n = 4 then Turn.atk else Turn.def
  succ n := match n with
    | 0 => [1, 2]
    | 1 => [4]
    | 2 => [3]
    | 3 => [4, 5]
    | 4 => [2]
    | _ => []
  isMated n := n == 5

theorem thm_01_path1_wins : WHistB ceGame 3 4 [1, 0] := by
  refine Or.inr ⟨by decide, Or.inl ⟨rfl, 2, by decide, ?_⟩⟩
  refine Or.inr ⟨by decide, Or.inr ⟨rfl, fun q hq => ?_⟩⟩
  have : q = 3 := by simpa [ceGame] using hq
  subst this
  refine Or.inr ⟨by decide, Or.inl ⟨rfl, 5, by decide, ?_⟩⟩
  exact ⟨by decide, rfl, rfl⟩

theorem thm_01_path2_loses : ∀ d, ¬ WHistB ceGame d 4 [3, 2, 0] := by
  intro d
  induction d with
  | zero =>
      intro h
      rcases h with ⟨_, ht, _⟩
      cases ht
  | succ d ih =>
      intro h
      rcases h with h0 | ⟨_, hstep⟩
      · exact ih h0
      · rcases hstep with ⟨_, q, hmem, hq⟩ | ⟨hdef, _⟩
        · have : q = 2 := by simpa [ceGame] using hmem
          subst this
          clear ih hmem
          induction d with
          | zero =>
              rcases hq with ⟨hnot, _, _⟩
              exact hnot (by decide)
          | succ d' ih' =>
              rcases hq with hq0 | ⟨hnot, _⟩
              · exact ih' hq0
              · exact hnot (by decide)
        · cases hdef

end Counterexamples

#print axioms wpos_mono
#print axioms histB_implies_pos
#print axioms wpos_to_histB_inv
#print axioms pos_implies_histB_empty
#print axioms root_equiv_empty
#print axioms thm_08_nomate_soundness
#print axioms thm_08_nomate_hist_soundness
#print axioms thm_05_hand_dominance_pos
#print axioms thm_dag_01_counterexample
#print axioms thm_01_path1_wins
#print axioms thm_01_path2_loses

section SatBoundThreshold

variable {Pos : Type} (G : Game Pos)

/-- Abstract SatBound value: Finite(n) or Infinite -/
inductive SatBoundVal
  | finite (n : Nat)
  | infinite
  deriving DecidableEq, Repr

def add1Bound : SatBoundVal → SatBoundVal
  | .finite n => .finite (n + 1)
  | .infinite => .infinite

def minBound : SatBoundVal → SatBoundVal → SatBoundVal
  | .finite a, .finite b => .finite (Nat.min a b)
  | .finite a, .infinite => .finite a
  | .infinite, .finite b => .finite b
  | .infinite, .infinite => .infinite

/-- Lower-bound satisfaction: `leOptNat d b` means `Finite d ≤ b` -/
def leOptNat (d : Nat) : SatBoundVal → Prop
  | .finite n => d ≤ n
  | .infinite => True

theorem leOptNat_of_succ {d : Nat} {b : SatBoundVal} (h : leOptNat (d + 1) b) :
    leOptNat d b := by
  cases b with
  | finite n => exact Nat.le_of_succ_le h
  | infinite => trivial

theorem leOptNat_of_add1 {d : Nat} {b : SatBoundVal} (h : leOptNat (d + 1) (add1Bound b)) :
    leOptNat d b := by
  cases b with
  | finite n => exact Nat.le_of_succ_le_succ h
  | infinite => trivial

theorem leOptNat_min_left {d : Nat} {a b : SatBoundVal} (h : leOptNat d (minBound a b)) :
    leOptNat d a := by
  cases a with
  | infinite => trivial
  | finite na =>
      cases b with
      | infinite => exact h
      | finite nb => exact Nat.le_trans h (Nat.min_le_left na nb)

theorem leOptNat_min_right {d : Nat} {a b : SatBoundVal} (h : leOptNat d (minBound a b)) :
    leOptNat d b := by
  cases b with
  | infinite => trivial
  | finite nb =>
      cases a with
      | infinite => exact h
      | finite na => exact Nat.le_trans h (Nat.min_le_right na nb)

/-- Abstract lower-bound proof tree (DAG unfolded along paths) -/
inductive LBTree (Pos : Type) where
  | noChecks (p : Pos)
  | repetition (p : Pos)
  | boundExhausted (p : Pos)
  | attackAll (p : Pos) (children : List (LBTree Pos))
  | defendChoice (p : Pos) (child : LBTree Pos)

def LBTree.pos {Pos : Type} : LBTree Pos → Pos
  | .noChecks p => p
  | .repetition p => p
  | .boundExhausted p => p
  | .attackAll p _ => p
  | .defendChoice p _ => p

mutual
  def lbVal {Pos : Type} : LBTree Pos → SatBoundVal
    | .noChecks _ => .infinite
    | .repetition _ => .infinite
    | .boundExhausted _ => .finite 0
    | .attackAll _ cs => add1Bound (lbFold cs)
    | .defendChoice _ c => add1Bound (lbVal c)

  def lbFold {Pos : Type} : List (LBTree Pos) → SatBoundVal
    | [] => .infinite
    | c :: cs => minBound (lbVal c) (lbFold cs)
end

theorem leOptNat_lbFold_mem {Pos : Type} {d : Nat} {c : LBTree Pos} {cs : List (LBTree Pos)}
    (hmem : c ∈ cs) (hle : leOptNat d (lbFold cs)) : leOptNat d (lbVal c) := by
  induction cs with
  | nil => cases hmem
  | cons hd tl ih =>
      simp only [lbFold] at hle
      rcases List.mem_cons.mp hmem with rfl | htl
      · exact leOptNat_min_left hle
      · exact ih htl (leOptNat_min_right hle)

/-- History-aware validity of LBTree.
    When `guardNotMated = true`, `boundExhausted p` enforces `¬(G.turn p = Turn.def ∧ G.isMated p = true)`. -/
def ValidLBTree (guardNotMated : Bool) : List Pos → LBTree Pos → Prop
  | _, .noChecks p => G.turn p = Turn.atk ∧ G.succ p = []
  | hist, .repetition p => p ∈ hist
  | _, .boundExhausted p =>
      if guardNotMated then (G.turn p = Turn.atk ∨ G.isMated p = false) else True
  | hist, .attackAll p cs =>
      G.turn p = Turn.atk ∧
      (∀ q ∈ G.succ p, ∃ c ∈ cs, c.pos = q) ∧
      (∀ c ∈ cs, ValidLBTree guardNotMated (p :: hist) c)
  | hist, .defendChoice p c =>
      G.turn p = Turn.def ∧ G.isMated p = false ∧
      c.pos ∈ G.succ p ∧ ValidLBTree guardNotMated (p :: hist) c

theorem whistB_not_mem_hist :
    ∀ d p hist, WHistB G d p hist → ¬(p ∈ hist) := by
  intro d
  induction d with
  | zero =>
      intro p hist h
      exact h.1
  | succ d ih =>
      intro p hist h
      rcases h with h0 | ⟨hnot, _⟩
      · exact ih p hist h0
      · exact hnot

/-- TASK-17 (1): When `BOUND_EXHAUSTED` is unguarded (`¬IsMated` not checked),
    `lb(root) ≥ Finite(d)` is UNSOUND.
    Counterexample: 2-node game 0(atk) -> 1(def, mated). -/
def mate1Game : Game Nat where
  turn n := if n = 0 then Turn.atk else Turn.def
  succ n := if n = 0 then [1] else []
  isMated n := n == 1

theorem thm_17_unchecked_bound_exhausted_unsound :
    let t := LBTree.attackAll 0 [LBTree.boundExhausted 1]
    ValidLBTree mate1Game false [] t ∧
    leOptNat 1 (lbVal t) ∧
    WPos mate1Game 1 0 := by
  intro t
  refine ⟨?_, ?_, ?_⟩
  · simp only [t, ValidLBTree]
    refine ⟨rfl, ?_, ?_⟩
    · intro q hq
      have : q = 1 := by simpa [mate1Game] using hq
      subst this
      exact ⟨LBTree.boundExhausted 1, by simp, rfl⟩
    · intro c hc
      simp at hc
      subst hc
      simp only [ValidLBTree]
      trivial
  · simp [t, lbVal, lbFold, add1Bound, minBound, leOptNat]
  · refine Or.inr (Or.inl ⟨rfl, 1, by simp [mate1Game], ?_⟩)
    exact ⟨rfl, rfl⟩

/-- TASK-17 (2): Soundness of `lb(root) ≥ Finite(d)` when `BOUND_EXHAUSTED`
    enforces `¬IsMated(P)` (`guardNotMated = true`). -/
theorem thm_17_guarded_lb_hist_soundness :
    ∀ d t hist, ValidLBTree G true hist t → leOptNat d (lbVal t) → ¬ WHistB G d t.pos hist := by
  intro d
  induction d with
  | zero =>
      intro t hist hvalid _ hw
      cases t with
      | noChecks p =>
          simp only [ValidLBTree] at hvalid
          simp only [LBTree.pos] at hw
          rcases hvalid with ⟨hatk, _⟩
          rcases hw with ⟨_, ht, _⟩
          rw [hatk] at ht; cases ht
      | repetition p =>
          simp only [ValidLBTree] at hvalid
          simp only [LBTree.pos] at hw
          exact whistB_not_mem_hist G 0 p hist hw hvalid
      | boundExhausted p =>
          simp only [ValidLBTree, ite_true] at hvalid
          simp only [LBTree.pos] at hw
          rcases hw with ⟨_, ht, hm⟩
          rcases hvalid with hatk | hm_false
          · rw [hatk] at ht; cases ht
          · rw [hm_false] at hm; cases hm
      | attackAll p cs =>
          simp only [ValidLBTree] at hvalid
          simp only [LBTree.pos] at hw
          rcases hvalid with ⟨hatk, _⟩
          rcases hw with ⟨_, ht, _⟩
          rw [hatk] at ht; cases ht
      | defendChoice p c =>
          simp only [ValidLBTree] at hvalid
          simp only [LBTree.pos] at hw
          rcases hvalid with ⟨_, hm_false, _⟩
          rcases hw with ⟨_, _, hm⟩
          rw [hm_false] at hm; cases hm
  | succ d ih =>
      intro t hist hvalid hle hw
      rcases hw with h0 | ⟨hnot, hstep⟩
      · exact ih t hist hvalid (leOptNat_of_succ hle) h0
      · cases t with
        | noChecks p =>
            simp only [ValidLBTree] at hvalid
            simp only [LBTree.pos] at hstep
            rcases hvalid with ⟨hatk, hsucc⟩
            rcases hstep with ⟨_, q, hmem, _⟩ | ⟨hdef, _⟩
            · rw [hsucc] at hmem; cases hmem
            · rw [hatk] at hdef; cases hdef
        | repetition p =>
            simp only [ValidLBTree] at hvalid
            simp only [LBTree.pos] at hnot
            exact hnot hvalid
        | boundExhausted p =>
            simp only [lbVal, leOptNat] at hle
            exact Nat.not_succ_le_zero d hle
        | attackAll p cs =>
            simp only [ValidLBTree] at hvalid
            simp only [LBTree.pos] at hstep
            rcases hvalid with ⟨hatk, hcov, hvalid_cs⟩
            rcases hstep with ⟨_, q, hmem_q, hq⟩ | ⟨hdef, _⟩
            · rcases hcov q hmem_q with ⟨c, hmem_c, hcpos⟩
              have hle_fold : leOptNat d (lbFold cs) := leOptNat_of_add1 hle
              have hle_c : leOptNat d (lbVal c) := leOptNat_lbFold_mem hmem_c hle_fold
              have hfail := ih c (p :: hist) (hvalid_cs c hmem_c) hle_c
              rw [hcpos] at hfail
              exact hfail hq
            · rw [hatk] at hdef; cases hdef
        | defendChoice p c =>
            simp only [ValidLBTree] at hvalid
            simp only [LBTree.pos] at hstep
            rcases hvalid with ⟨hdef, _, hmem_c, hvalid_c⟩
            rcases hstep with ⟨hatk, _⟩ | ⟨_, hall⟩
            · rw [hdef] at hatk; cases hatk
            · have hle_c : leOptNat d (lbVal c) := leOptNat_of_add1 hle
              exact ih c (p :: hist) hvalid_c hle_c (hall c.pos hmem_c)

theorem thm_17_guarded_lb_root_soundness (t : LBTree Pos) (d : Nat)
    (hvalid : ValidLBTree G true [] t) (hle : leOptNat d (lbVal t)) :
    ¬ WPos G d t.pos := by
  intro hw
  exact thm_17_guarded_lb_hist_soundness G d t [] hvalid hle (pos_implies_histB_empty G d t.pos hw)

/-- TASK-17 (3): When `BOUND_EXHAUSTED` is unguarded (`guardNotMated = false`),
    `lb(root) ≥ Finite(d + 1)` is sound (and tight by `thm_17_unchecked_bound_exhausted_unsound`). -/
theorem thm_17_unguarded_lb_hist_requires_d_plus_1 :
    ∀ d t hist, ValidLBTree G false hist t → leOptNat (d + 1) (lbVal t) → ¬ WHistB G d t.pos hist := by
  intro d
  induction d with
  | zero =>
      intro t hist hvalid hle hw
      cases t with
      | noChecks p =>
          simp only [ValidLBTree] at hvalid
          simp only [LBTree.pos] at hw
          rcases hvalid with ⟨hatk, _⟩
          rcases hw with ⟨_, ht, _⟩
          rw [hatk] at ht; cases ht
      | repetition p =>
          simp only [ValidLBTree] at hvalid
          simp only [LBTree.pos] at hw
          exact whistB_not_mem_hist G 0 p hist hw hvalid
      | boundExhausted p =>
          simp only [lbVal, leOptNat] at hle
          exact Nat.not_succ_le_zero 0 hle
      | attackAll p cs =>
          simp only [ValidLBTree] at hvalid
          simp only [LBTree.pos] at hw
          rcases hvalid with ⟨hatk, _⟩
          rcases hw with ⟨_, ht, _⟩
          rw [hatk] at ht; cases ht
      | defendChoice p c =>
          simp only [ValidLBTree] at hvalid
          simp only [LBTree.pos] at hw
          rcases hvalid with ⟨_, hm_false, _⟩
          rcases hw with ⟨_, _, hm⟩
          rw [hm_false] at hm; cases hm
  | succ d ih =>
      intro t hist hvalid hle hw
      rcases hw with h0 | ⟨hnot, hstep⟩
      · exact ih t hist hvalid (leOptNat_of_succ hle) h0
      · cases t with
        | noChecks p =>
            simp only [ValidLBTree] at hvalid
            simp only [LBTree.pos] at hstep
            rcases hvalid with ⟨hatk, hsucc⟩
            rcases hstep with ⟨_, q, hmem, _⟩ | ⟨hdef, _⟩
            · rw [hsucc] at hmem; cases hmem
            · rw [hatk] at hdef; cases hdef
        | repetition p =>
            simp only [ValidLBTree] at hvalid
            simp only [LBTree.pos] at hnot
            exact hnot hvalid
        | boundExhausted p =>
            simp only [lbVal, leOptNat] at hle
            exact Nat.not_succ_le_zero (d + 1) hle
        | attackAll p cs =>
            simp only [ValidLBTree] at hvalid
            simp only [LBTree.pos] at hstep
            rcases hvalid with ⟨hatk, hcov, hvalid_cs⟩
            rcases hstep with ⟨_, q, hmem_q, hq⟩ | ⟨hdef, _⟩
            · rcases hcov q hmem_q with ⟨c, hmem_c, hcpos⟩
              have hle_fold : leOptNat (d + 1) (lbFold cs) := leOptNat_of_add1 hle
              have hle_c : leOptNat (d + 1) (lbVal c) := leOptNat_lbFold_mem hmem_c hle_fold
              have hfail := ih c (p :: hist) (hvalid_cs c hmem_c) hle_c
              rw [hcpos] at hfail
              exact hfail hq
            · rw [hatk] at hdef; cases hdef
        | defendChoice p c =>
            simp only [ValidLBTree] at hvalid
            simp only [LBTree.pos] at hstep
            rcases hvalid with ⟨hdef, _, hmem_c, hvalid_c⟩
            rcases hstep with ⟨hatk, _⟩ | ⟨_, hall⟩
            · rw [hdef] at hatk; cases hatk
            · have hle_c : leOptNat (d + 1) (lbVal c) := leOptNat_of_add1 hle
              exact ih c (p :: hist) hvalid_c hle_c (hall c.pos hmem_c)

theorem thm_17_unguarded_lb_root_requires_d_plus_1 (t : LBTree Pos) (d : Nat)
    (hvalid : ValidLBTree G false [] t) (hle : leOptNat (d + 1) (lbVal t)) :
    ¬ WPos G d t.pos := by
  intro hw
  exact thm_17_unguarded_lb_hist_requires_d_plus_1 G d t [] hvalid hle (pos_implies_histB_empty G d t.pos hw)

end SatBoundThreshold

#print axioms thm_17_unchecked_bound_exhausted_unsound
#print axioms thm_17_guarded_lb_hist_soundness
#print axioms thm_17_guarded_lb_root_soundness
#print axioms thm_17_unguarded_lb_hist_requires_d_plus_1
#print axioms thm_17_unguarded_lb_root_requires_d_plus_1

section MudaaiTheory

variable {Pos : Type} (G : Game Pos)

/-- Edge-priced finite forced-mate predicate (TASK-23):
    `PriceWins G price h n p` means attacker can force mate from `p`
    with strategy-tree height ≤ `h` and total edge cost ≤ `n`. -/
inductive PriceWins (price : Pos → Pos → Nat) : Nat → Nat → Pos → Prop where
  | mated {h n p} :
      G.turn p = Turn.def → G.isMated p = true →
      PriceWins price h n p
  | atk {h n k p q} :
      G.turn p = Turn.atk → q ∈ G.succ p →
      PriceWins price h k q → price p q + k ≤ n →
      PriceWins price (h + 1) n p
  | defender {h n p} :
      G.turn p = Turn.def → G.isMated p = false →
      (∃ q, q ∈ G.succ p) →
      (∀ q ∈ G.succ p, price p q ≤ n) →
      (∀ q ∈ G.succ p, PriceWins price h (n - price p q) q) →
      PriceWins price (h + 1) n p

/-- Monotonicity: lowering edge prices and raising budget preserves winning (V_T ≤ V_S) -/
theorem thm_23_price_wins_mono {p1 p2 : Pos → Pos → Nat} {h n1 n2 : Nat} {s : Pos}
    (hw : PriceWins G p1 h n1 s) (hn : n1 ≤ n2)
    (hp : ∀ x y, p2 x y ≤ p1 x y) :
    PriceWins G p2 h n2 s := by
  induction hw generalizing n2 with
  | mated ht hm =>
      exact PriceWins.mated ht hm
  | @atk h n k p q hatk hmem _ hcost ih =>
      have hle := hp p q
      exact PriceWins.atk hatk hmem (ih (Nat.le_refl k)) (by omega)
  | @defender h n p hdef hm hex hcap hall ih =>
      refine PriceWins.defender hdef hm hex (fun q hmem => ?_) (fun q hmem => ?_)
      · have hle := hp p q
        have hc := hcap q hmem
        omega
      · have hle := hp p q
        exact ih q hmem (by omega)

/-- Local parent-value preservation iff (SEMANTICS.md §4.3, TASK-23) -/
theorem thm_23_local_preservation_iff (B K v : Nat) :
    Nat.max B (Nat.min K (2 + v)) = Nat.max B (Nat.min K (1 + v)) ↔
    (Nat.min K (2 + v) ≤ B ∨ Nat.min K (2 + v) = Nat.min K (1 + v)) := by
  simp only [Nat.max_def, Nat.min_def]
  by_cases h1 : K ≤ 2 + v <;> by_cases h2 : K ≤ 1 + v <;>
    by_cases h3 : B ≤ 2 + v <;> by_cases h4 : B ≤ 1 + v <;>
    by_cases h5 : B ≤ K <;>
    simp [h1, h2, h3, h4, h5] <;> omega

/-- Simultaneous reduction non-preservation counterexample (TASK-23):
    4-node game: 0(def) -> [1, 2], 1(atk) -> [3], 2(atk) -> [3], 3(def, mated).
    Each single capture zeroing preserves parent value 2,
    but zeroing both drops parent value to 1 (< 2). -/
def simGame : Game Nat where
  turn n := if n = 1 ∨ n = 2 then Turn.atk else Turn.def
  succ n := match n with
    | 0 => [1, 2]
    | 1 => [3]
    | 2 => [3]
    | _ => []
  isMated n := n == 3

def unitPrice : Nat → Nat → Nat := fun _ _ => 1
def zero1Price : Nat → Nat → Nat := fun x y => if x = 1 ∧ y = 3 then 0 else 1
def zero2Price : Nat → Nat → Nat := fun x y => if x = 2 ∧ y = 3 then 0 else 1
def zeroBothPrice : Nat → Nat → Nat := fun x y => if (x = 1 ∨ x = 2) ∧ y = 3 then 0 else 1

theorem sim_unit_not_1 : ∀ h, ¬ PriceWins simGame unitPrice h 1 0 := by
  intro h hw
  cases hw with
  | mated _ hm => simp [simGame] at hm
  | atk hatk _ _ _ => simp [simGame] at hatk
  | defender _ _ _ _ hall =>
      have h1 := hall 1 (by simp [simGame])
      cases h1 with
      | mated _ hm => simp [simGame] at hm
      | @atk _ _ _ _ q' _ hmem _ hcost =>
          have hq3 : q' = 3 := by simpa [simGame] using hmem
          subst hq3
          simp [unitPrice] at hcost
      | defender hdef _ _ _ _ => simp [simGame] at hdef

theorem sim_zero1_not_1 : ∀ h, ¬ PriceWins simGame zero1Price h 1 0 := by
  intro h hw
  cases hw with
  | mated _ hm => simp [simGame] at hm
  | atk hatk _ _ _ => simp [simGame] at hatk
  | defender _ _ _ _ hall =>
      have h2 := hall 2 (by simp [simGame])
      cases h2 with
      | mated _ hm => simp [simGame] at hm
      | @atk _ _ _ _ q' _ hmem _ hcost =>
          have hq3 : q' = 3 := by simpa [simGame] using hmem
          subst hq3
          simp [zero1Price] at hcost
      | defender hdef _ _ _ _ => simp [simGame] at hdef

theorem sim_zero2_not_1 : ∀ h, ¬ PriceWins simGame zero2Price h 1 0 := by
  intro h hw
  cases hw with
  | mated _ hm => simp [simGame] at hm
  | atk hatk _ _ _ => simp [simGame] at hatk
  | defender _ _ _ _ hall =>
      have h1 := hall 1 (by simp [simGame])
      cases h1 with
      | mated _ hm => simp [simGame] at hm
      | @atk _ _ _ _ q' _ hmem _ hcost =>
          have hq3 : q' = 3 := by simpa [simGame] using hmem
          subst hq3
          simp [zero2Price] at hcost
      | defender hdef _ _ _ _ => simp [simGame] at hdef

theorem sim_zeroBoth_wins_1 : PriceWins simGame zeroBothPrice 2 1 0 := by
  refine PriceWins.defender rfl rfl ⟨1, by simp [simGame]⟩ (fun q hq => ?_) (fun q hq => ?_)
  · have h12 : q = 1 ∨ q = 2 := by simpa [simGame] using hq
    rcases h12 with rfl | rfl <;> simp [zeroBothPrice]
  · have h12 : q = 1 ∨ q = 2 := by simpa [simGame] using hq
    rcases h12 with rfl | rfl
    · exact PriceWins.atk (k := 0) (q := 3) (by simp [simGame]) (by simp [simGame])
        (PriceWins.mated rfl rfl) (by simp [zeroBothPrice])
    · exact PriceWins.atk (k := 0) (q := 3) (by simp [simGame]) (by simp [simGame])
        (PriceWins.mated rfl rfl) (by simp [zeroBothPrice])

/-- S5 Path Monotonicity (Soundness of `P_now ⊆ P_proof` cache guard, TASK-23) -/
theorem thm_23_s5_path_monotone_subset :
    ∀ d p hist1 hist2, (∀ q, q ∈ hist1 → q ∈ hist2) →
      WHistB G d p hist2 → WHistB G d p hist1 := by
  intro d
  induction d with
  | zero =>
      intro p hist1 hist2 hsub ⟨hnot2, ht, hm⟩
      exact ⟨fun h1 => hnot2 (hsub p h1), ht, hm⟩
  | succ d ih =>
      intro p hist1 hist2 hsub hw
      rcases hw with h0 | ⟨hnot2, hstep⟩
      · exact Or.inl (ih p hist1 hist2 hsub h0)
      · have hnot1 : ¬(p ∈ hist1) := fun h1 => hnot2 (hsub p h1)
        have hsub' : ∀ q, q ∈ (p :: hist1) → q ∈ (p :: hist2) := by
          intro q hq
          rcases List.mem_cons.mp hq with rfl | htail
          · exact List.mem_cons_self
          · exact List.mem_cons_of_mem p (hsub q htail)
        rcases hstep with ⟨hatk, q, hmem, hq⟩ | ⟨hdef, hall⟩
        · exact Or.inr ⟨hnot1, Or.inl ⟨hatk, q, hmem, ih q (p :: hist1) (p :: hist2) hsub' hq⟩⟩
        · exact Or.inr ⟨hnot1, Or.inr ⟨hdef, fun q hmem => ih q (p :: hist1) (p :: hist2) hsub' (hall q hmem)⟩⟩

end MudaaiTheory

#print axioms thm_23_price_wins_mono
#print axioms thm_23_local_preservation_iff
#print axioms sim_unit_not_1
#print axioms sim_zero1_not_1
#print axioms sim_zero2_not_1
#print axioms sim_zeroBoth_wins_1
#print axioms thm_23_s5_path_monotone_subset

section MudaaiComposition

variable {Pos : Type} (G : Game Pos)

/-- Height monotonicity of PriceWins (TASK-27) -/
theorem price_wins_height_mono {price : Pos → Pos → Nat} {h1 h2 n : Nat} {p : Pos}
    (hle : h1 ≤ h2) (hw : PriceWins G price h1 n p) : PriceWins G price h2 n p := by
  induction hw generalizing h2 with
  | mated ht hm =>
      exact PriceWins.mated ht hm
  | @atk h n k p q hatk hmem _ hcost ih =>
      cases h2 with
      | zero => omega
      | succ h' => exact PriceWins.atk hatk hmem (ih (by omega)) hcost
  | @defender h n p hdef hm hex hcap _ ih =>
      cases h2 with
      | zero => omega
      | succ h' => exact PriceWins.defender hdef hm hex hcap (fun q hq => ih q hq (by omega))

/-- Uniform height witness over a finite list of successor positions -/
theorem list_max_witness {P : Pos → Nat → Prop}
    (hmono : ∀ q h1 h2, h1 ≤ h2 → P q h1 → P q h2) :
    ∀ (L : List Pos), (∀ q ∈ L, ∃ h, P q h) → ∃ H, ∀ q ∈ L, P q H
  | [], _ => ⟨0, fun _ hmem => by cases hmem⟩
  | a :: as, hall => by
      rcases hall a (by simp) with ⟨ha, hPa⟩
      have htail : ∀ q ∈ as, ∃ h, P q h := fun q hq => hall q (by simp [hq])
      rcases list_max_witness hmono as htail with ⟨Has, hPas⟩
      refine ⟨Nat.max ha Has, fun q hmem => ?_⟩
      rcases List.mem_cons.mp hmem with rfl | hmem_as
      · exact hmono q ha (Nat.max ha Has) (Nat.le_max_left ha Has) hPa
      · exact hmono q Has (Nat.max ha Has) (Nat.le_max_right ha Has) (hPas q hmem_as)

/-- Local Subtree Replacement Soundness (TASK-27):
    If `p2` only modifies outgoing edges of a single position `u`, and `u` preserves
    all winning budgets from `p2` to `p1`, then EVERY position `s` preserves
    all winning budgets from `p2` to `p1`. -/
theorem thm_27_local_subtree_sound [DecidableEq Pos]
    {p1 p2 : Pos → Pos → Nat} {u : Pos}
    (hother : ∀ x y, x ≠ u → p2 x y = p1 x y)
    (hlocal : ∀ b, (∃ h, PriceWins G p2 h b u) → (∃ h, PriceWins G p1 h b u)) :
    ∀ h b s, PriceWins G p2 h b s → ∃ h', PriceWins G p1 h' b s := by
  intro h b s hw
  induction hw with
  | mated ht hm =>
      exact ⟨0, PriceWins.mated ht hm⟩
  | @atk h n k p q hatk hmem hq hcost ih =>
      by_cases hpu : p = u
      · subst hpu
        exact hlocal n ⟨h + 1, PriceWins.atk hatk hmem hq hcost⟩
      · have heq := hother p q hpu
        rcases ih with ⟨hq_h, hq_w⟩
        exact ⟨hq_h + 1, PriceWins.atk hatk hmem hq_w (by omega)⟩
  | @defender h n p hdef hm hex hcap hall ih =>
      by_cases hpu : p = u
      · subst hpu
        exact hlocal n ⟨h + 1, PriceWins.defender hdef hm hex hcap hall⟩
      · have hcap1 : ∀ q ∈ G.succ p, p1 p q ≤ n := by
          intro q hmem
          have heq := hother p q hpu
          have hc := hcap q hmem
          omega
        have hall_ex : ∀ q ∈ G.succ p, ∃ hq, PriceWins G p1 hq (n - p1 p q) q := by
          intro q hmem
          have heq := hother p q hpu
          rcases ih q hmem with ⟨hq, hwq⟩
          rw [← heq]
          exact ⟨hq, hwq⟩
        have hmono : ∀ q h1 h2, h1 ≤ h2 →
            PriceWins G p1 h1 (n - p1 p q) q → PriceWins G p1 h2 (n - p1 p q) q :=
          fun q _ _ hle hwq => price_wins_height_mono G hle hwq
        rcases list_max_witness hmono (G.succ p) hall_ex with ⟨H, hH⟩
        exact ⟨H + 1, PriceWins.defender hdef hm hex hcap1 hH⟩

/-- Global Value Preservation under Single-Node Local Reduction (TASK-27) -/
theorem thm_27_global_value_preservation [DecidableEq Pos]
    {p1 p2 : Pos → Pos → Nat} {u : Pos}
    (hle : ∀ x y, p2 x y ≤ p1 x y)
    (hother : ∀ x y, x ≠ u → p2 x y = p1 x y)
    (hlocal : ∀ b, (∃ h, PriceWins G p2 h b u) → (∃ h, PriceWins G p1 h b u)) :
    ∀ s b, (∃ h, PriceWins G p2 h b s) ↔ (∃ h, PriceWins G p1 h b s) := by
  intro s b
  constructor
  · intro ⟨h, hw⟩
    exact thm_27_local_subtree_sound G hother hlocal h b s hw
  · intro ⟨h, hw⟩
    exact ⟨h, thm_23_price_wins_mono G hw (Nat.le_refl b) hle⟩

/-- Sequential Composition of Re-evaluated Value-Preserving Reductions (TASK-27) -/
def ChainPreserves (G : Game Pos) (p0 : Pos → Pos → Nat) :
    List (Pos → Pos → Nat) → Prop
  | [] => True
  | p1 :: ps =>
      (∀ s b, (∃ h, PriceWins G p1 h b s) ↔ (∃ h, PriceWins G p0 h b s)) ∧
      ChainPreserves G p1 ps

def lastPrice {Pos : Type} (p0 : Pos → Pos → Nat) :
    List (Pos → Pos → Nat) → (Pos → Pos → Nat)
  | [] => p0
  | p1 :: ps => lastPrice p1 ps

theorem thm_27_seq_composition (p0 : Pos → Pos → Nat) (ps : List (Pos → Pos → Nat))
    (hchain : ChainPreserves G p0 ps) :
    ∀ s b, (∃ h, PriceWins G (lastPrice p0 ps) h b s) ↔ (∃ h, PriceWins G p0 h b s) := by
  induction ps generalizing p0 with
  | nil =>
      intro s b
      rfl
  | cons p1 ps ih =>
      rcases hchain with ⟨h1, htail⟩
      intro s b
      exact (ih p1 htail s b).trans (h1 s b)

/-- Exact winning price threshold predicate (TASK-27) -/
def ExactPrice (price : Pos → Pos → Nat) (p : Pos) (v : Nat) : Prop :=
  (∃ h, PriceWins G price h v p) ∧ (∀ n < v, ∀ h, ¬ PriceWins G price h n p)

theorem sim_unit_wins_2 : PriceWins simGame unitPrice 2 2 0 := by
  refine PriceWins.defender rfl rfl ⟨1, by simp [simGame]⟩ (fun q hq => ?_) (fun q hq => ?_)
  · have h12 : q = 1 ∨ q = 2 := by simpa [simGame] using hq
    rcases h12 with rfl | rfl <;> simp [unitPrice]
  · have h12 : q = 1 ∨ q = 2 := by simpa [simGame] using hq
    rcases h12 with rfl | rfl
    · exact PriceWins.atk (k := 0) (q := 3) (by simp [simGame]) (by simp [simGame])
        (PriceWins.mated rfl rfl) (by simp [unitPrice])
    · exact PriceWins.atk (k := 0) (q := 3) (by simp [simGame]) (by simp [simGame])
        (PriceWins.mated rfl rfl) (by simp [unitPrice])

theorem sim_exact_2_unit : ExactPrice simGame unitPrice 0 2 := by
  refine ⟨⟨2, sim_unit_wins_2⟩, fun n hn h hw => ?_⟩
  have hn1 : n ≤ 1 := by omega
  exact sim_unit_not_1 h (thm_23_price_wins_mono simGame hw hn1 (fun _ _ => Nat.le_refl _))

theorem sim_exact_2_zero1 : ExactPrice simGame zero1Price 0 2 := by
  have hw2 : PriceWins simGame zero1Price 2 2 0 :=
    thm_23_price_wins_mono simGame sim_unit_wins_2 (Nat.le_refl 2)
      (fun x y => by by_cases hx : x = 1 ∧ y = 3 <;> simp [unitPrice, zero1Price, hx])
  refine ⟨⟨2, hw2⟩, fun n hn h hw => ?_⟩
  have hn1 : n ≤ 1 := by omega
  exact sim_zero1_not_1 h (thm_23_price_wins_mono simGame hw hn1 (fun _ _ => Nat.le_refl _))

theorem sim_exact_2_zero2 : ExactPrice simGame zero2Price 0 2 := by
  have hw2 : PriceWins simGame zero2Price 2 2 0 :=
    thm_23_price_wins_mono simGame sim_unit_wins_2 (Nat.le_refl 2)
      (fun x y => by by_cases hx : x = 2 ∧ y = 3 <;> simp [unitPrice, zero2Price, hx])
  refine ⟨⟨2, hw2⟩, fun n hn h hw => ?_⟩
  have hn1 : n ≤ 1 := by omega
  exact sim_zero2_not_1 h (thm_23_price_wins_mono simGame hw hn1 (fun _ _ => Nat.le_refl _))

/-- Order-dependence & non-confluence of maximal safe reductions (TASK-27):
    Both `zero1Price` and `zero2Price` individually preserve root value 2,
    but their combination `zeroBothPrice` drops root value to ≤ 1. -/
theorem thm_27_non_confluence :
    ExactPrice simGame unitPrice 0 2 ∧
    ExactPrice simGame zero1Price 0 2 ∧
    ExactPrice simGame zero2Price 0 2 ∧
    ¬ ExactPrice simGame zeroBothPrice 0 2 := by
  refine ⟨sim_exact_2_unit, sim_exact_2_zero1, sim_exact_2_zero2, fun ⟨_, hno⟩ => ?_⟩
  exact hno 1 (by decide) 2 sim_zeroBoth_wins_1

end MudaaiComposition

#print axioms price_wins_height_mono
#print axioms thm_27_local_subtree_sound
#print axioms thm_27_global_value_preservation
#print axioms thm_27_seq_composition
#print axioms thm_27_non_confluence

section CompositionAndSakui

variable {Pos : Type} (G : Game Pos)

/-- Uniqueness of ExactPrice (TASK-33) -/
theorem thm_33_exact_price_unique {price : Pos → Pos → Nat} {p : Pos} {v1 v2 : Nat}
    (h1 : ExactPrice G price p v1) (h2 : ExactPrice G price p v2) : v1 = v2 := by
  rcases Nat.lt_trichotomy v1 v2 with hlt | rfl | hgt
  · rcases h1.1 with ⟨h, hw⟩
    exact absurd hw (h2.2 v1 hlt h)
  · rfl
  · rcases h2.1 with ⟨h, hw⟩
    exact absurd hw (h1.2 v2 hgt h)

/-- Global ExactPrice preservation under single-node local reduction (TASK-33) -/
theorem thm_33_global_exact_preservation [DecidableEq Pos]
    {p1 p2 : Pos → Pos → Nat} {u : Pos}
    (hle : ∀ x y, p2 x y ≤ p1 x y)
    (hother : ∀ x y, x ≠ u → p2 x y = p1 x y)
    (hlocal : ∀ b, (∃ h, PriceWins G p2 h b u) → (∃ h, PriceWins G p1 h b u)) :
    ∀ s v, ExactPrice G p2 s v ↔ ExactPrice G p1 s v := by
  intro s v
  have hiff := thm_27_global_value_preservation G hle hother hlocal
  constructor
  · intro ⟨hw, hmin⟩
    refine ⟨(hiff s v).mp hw, fun n hn h hwn => ?_⟩
    rcases (hiff s n).mpr ⟨h, hwn⟩ with ⟨h', hwn'⟩
    exact hmin n hn h' hwn'
  · intro ⟨hw, hmin⟩
    refine ⟨(hiff s v).mpr hw, fun n hn h hwn => ?_⟩
    rcases (hiff s n).mp ⟨h, hwn⟩ with ⟨h', hwn'⟩
    exact hmin n hn h' hwn'

/-- Sequential ExactPrice preservation across a re-evaluated reduction chain (TASK-33) -/
theorem thm_33_seq_exact_preservation (p0 : Pos → Pos → Nat) (ps : List (Pos → Pos → Nat))
    (hchain : ChainPreserves G p0 ps) :
    ∀ s v, ExactPrice G (lastPrice p0 ps) s v ↔ ExactPrice G p0 s v := by
  intro s v
  have hiff := thm_27_seq_composition G p0 ps hchain
  constructor
  · intro ⟨hw, hmin⟩
    refine ⟨(hiff s v).mp hw, fun n hn h hwn => ?_⟩
    rcases (hiff s n).mpr ⟨h, hwn⟩ with ⟨h', hwn'⟩
    exact hmin n hn h' hwn'
  · intro ⟨hw, hmin⟩
    refine ⟨(hiff s v).mpr hw, fun n hn h hwn => ?_⟩
    rcases (hiff s n).mp ⟨h, hwn⟩ with ⟨h', hwn'⟩
    exact hmin n hn h' hwn'

/-- Positional shortest mate value predicate (TASK-34) -/
def ShortestPos (p : Pos) (v : Nat) : Prop :=
  WPos G v p ∧ ∀ n < v, ¬ WPos G n p

theorem thm_34_shortest_pos_unique {p : Pos} {v1 v2 : Nat}
    (h1 : ShortestPos G p v1) (h2 : ShortestPos G p v2) : v1 = v2 := by
  rcases Nat.lt_trichotomy v1 v2 with hlt | rfl | hgt
  · exact absurd h1.1 (h2.2 v1 hlt)
  · rfl
  · exact absurd h2.1 (h1.2 v2 hgt)

/-- Cook-free attacker move predicate at node `p` for shortest mate `v + 1` (TASK-34):
    `m_sakui` wins in `v` plies, and no alternative successor `m'` wins in `v` plies. -/
def CookFreeAt (p : Pos) (v : Nat) (m_sakui : Pos) : Prop :=
  G.turn p = Turn.atk ∧
  m_sakui ∈ G.succ p ∧
  WPos G v m_sakui ∧
  (∀ m' ∈ G.succ p, m' ≠ m_sakui → ¬ WPos G v m')

/-- Uniqueness of cook-free attacker choice at an ATK node (TASK-34) -/
theorem thm_34_cook_free_unique_move {p : Pos} {v : Nat} {m1 m2 : Pos}
    (hc1 : CookFreeAt G p v m1) (hc2 : CookFreeAt G p v m2) : m1 = m2 :=
  Classical.byContradiction fun hne =>
    hc1.2.2.2 m2 hc2.2.1 (fun heq => hne heq.symm) hc2.2.2.1

/-- Order-independent Sakui value certification (TASK-34):
    If two reduction sequences `pA` and `pB` both preserve `ExactPrice` wrt `p0`,
    they agree on `ExactPrice` at every node regardless of reduction order. -/
theorem thm_34_order_independent_sakui_cert
    {p0 pA pB : Pos → Pos → Nat}
    (hA : ∀ s v, ExactPrice G pA s v ↔ ExactPrice G p0 s v)
    (hB : ∀ s v, ExactPrice G pB s v ↔ ExactPrice G p0 s v) :
    ∀ s v, ExactPrice G pA s v ↔ ExactPrice G pB s v := by
  intro s v
  exact (hA s v).trans (hB s v).symm

end CompositionAndSakui

#print axioms thm_33_exact_price_unique
#print axioms thm_33_global_exact_preservation
#print axioms thm_33_seq_exact_preservation
#print axioms thm_34_shortest_pos_unique
#print axioms thm_34_cook_free_unique_move
#print axioms thm_34_order_independent_sakui_cert

section ShogiBridge

/-- Concrete Shogi ruleset interface bridging 9x9 implementation (`ExactBoardKey` + legal move generators)
    to the abstract `Game State` model (ASM-BRIDGE-01..03, TASK-40). -/
structure ShogiRulesetBridge (State Move : Type) where
  turn : State → Turn
  isInCheck : State → Turn → Bool
  legalChecks : State → List Move
  legalEvasions : State → List Move
  applyMove : State → Move → State

def ShogiRulesetBridge.toGame {State Move : Type} (B : ShogiRulesetBridge State Move) : Game State where
  turn := B.turn
  succ s := match B.turn s with
    | Turn.atk => (B.legalChecks s).map (B.applyMove s)
    | Turn.def => (B.legalEvasions s).map (B.applyMove s)
  isMated s := decide (B.turn s = Turn.def) && B.isInCheck s Turn.def && (B.legalEvasions s).isEmpty

theorem thm_40_bridge_mated_iff {State Move : Type} (B : ShogiRulesetBridge State Move) (s : State) :
    B.toGame.isMated s = true ↔
      B.turn s = Turn.def ∧ B.isInCheck s Turn.def = true ∧ B.legalEvasions s = [] := by
  simp only [ShogiRulesetBridge.toGame, Bool.and_eq_true, decide_eq_true_eq, List.isEmpty_iff]
  constructor
  · rintro ⟨⟨ht, hc⟩, he⟩
    exact ⟨ht, hc, he⟩
  · rintro ⟨ht, hc, he⟩
    exact ⟨⟨ht, hc⟩, he⟩

theorem thm_40_bridge_root_equiv {State Move : Type} (B : ShogiRulesetBridge State Move) :
    ∀ d s, WPos B.toGame d s ↔ WHistB B.toGame d s [] :=
  root_equiv_empty B.toGame

theorem thm_40_bridge_satbound_sound {State Move : Type} (B : ShogiRulesetBridge State Move) :
    ∀ (t : LBTree State) d,
      ValidLBTree B.toGame true [] t → leOptNat d (lbVal t) → ¬ WPos B.toGame d t.pos :=
  fun t d hvalid hle => thm_17_guarded_lb_root_soundness B.toGame t d hvalid hle

theorem thm_40_bridge_nomate_sound {State Move : Type} (B : ShogiRulesetBridge State Move) :
    ∀ S, IsClosedDefenderSet B.toGame S → ∀ d s, S s → ¬ WPos B.toGame d s :=
  thm_08_nomate_soundness B.toGame

/-- Concrete hand-dominance conditions on ShogiRulesetBridge (TASK-37 / TASK-40) -/
def ShogiHandDominates {State Move : Type} (B : ShogiRulesetBridge State Move)
    (le : State → State → Prop) : Prop :=
  ∀ s s', le s s' →
    B.turn s = B.turn s' ∧
    (B.turn s = Turn.def → B.isInCheck s Turn.def = true → B.isInCheck s' Turn.def = true) ∧
    (B.turn s = Turn.atk →
      ∀ m ∈ B.legalChecks s, ∃ m' ∈ B.legalChecks s', le (B.applyMove s m) (B.applyMove s' m')) ∧
    (B.turn s = Turn.def →
      ∀ m' ∈ B.legalEvasions s', ∃ m ∈ B.legalEvasions s, le (B.applyMove s m) (B.applyMove s' m'))

theorem thm_40_bridge_hand_dominance_pos {State Move : Type}
    (B : ShogiRulesetBridge State Move) (le : State → State → Prop)
    (hdom : ShogiHandDominates B le) :
    ∀ d s s', le s s' → WPos B.toGame d s → WPos B.toGame d s' := by
  apply thm_05_hand_dominance_pos B.toGame le
  intro s s' hle
  rcases hdom s s' hle with ⟨hteq, hchk, hatk, hdef⟩
  refine ⟨hteq, ?_, ?_, ?_⟩
  · intro ht hm
    rw [thm_40_bridge_mated_iff] at hm ⊢
    rcases hm with ⟨_, hcs, hes⟩
    refine ⟨hteq.symm.trans ht, hchk ht hcs, ?_⟩
    cases hlist : B.legalEvasions s' with
    | nil => rfl
    | cons m' _ =>
        have hmem' : m' ∈ B.legalEvasions s' := by simp [hlist]
        rcases hdef ht m' hmem' with ⟨m, hmem, _⟩
        rw [hes] at hmem
        cases hmem
  · intro hta q hq
    simp only [ShogiRulesetBridge.toGame] at hta hq
    rw [hta] at hq
    simp only [List.mem_map] at hq
    rcases hq with ⟨m, hm, rfl⟩
    rcases hatk hta m hm with ⟨m', hm', hle'⟩
    refine ⟨B.applyMove s' m', ?_, hle'⟩
    simp only [ShogiRulesetBridge.toGame]
    rw [hteq.symm.trans hta]
    exact List.mem_map.mpr ⟨m', hm', rfl⟩
  · intro htd q' hq'
    simp only [ShogiRulesetBridge.toGame] at htd hq'
    rw [hteq.symm.trans htd] at hq'
    simp only [List.mem_map] at hq'
    rcases hq' with ⟨m', hm', rfl⟩
    rcases hdef htd m' hm' with ⟨m, hm, hle'⟩
    refine ⟨B.applyMove s m, ?_, hle'⟩
    simp only [ShogiRulesetBridge.toGame]
    rw [htd]
    exact List.mem_map.mpr ⟨m, hm, rfl⟩

end ShogiBridge

#print axioms thm_40_bridge_mated_iff
#print axioms thm_40_bridge_root_equiv
#print axioms thm_40_bridge_satbound_sound
#print axioms thm_40_bridge_nomate_sound
#print axioms thm_40_bridge_hand_dominance_pos

section Task46MudaaiRefinement

variable {Pos : Type} (G : Game Pos)

/-- Safe reduction over candidate edge subset `C` (TASK-46):
    `p` only lowers costs on edges in `C`, is `≤ p0`, and preserves `ExactPrice` at `root`. -/
def IsSafeReductionOn (C : List (Pos × Pos)) (p0 p : Pos → Pos → Nat) (root : Pos) (v : Nat) : Prop :=
  (∀ x y, p x y ≤ p0 x y) ∧
  (∀ x y, (x, y) ∉ C → p x y = p0 x y) ∧
  ExactPrice G p0 root v ∧
  ExactPrice G p root v

/-- Maximal safe reduction on `C`: no proper further zeroing within `C` preserves `ExactPrice`. -/
def IsMaximalSafeOn (C : List (Pos × Pos)) (p0 p : Pos → Pos → Nat) (root : Pos) (v : Nat) : Prop :=
  IsSafeReductionOn G C p0 p root v ∧
  ∀ p', (∀ x y, p' x y ≤ p x y) → IsSafeReductionOn G C p0 p' root v → ∀ x y, p' x y = p x y

/-- Greatest (maximum) safe reduction on `C`: dominates every safe reduction on `C`. -/
def IsGreatestSafeOn (C : List (Pos × Pos)) (p0 p : Pos → Pos → Nat) (root : Pos) (v : Nat) : Prop :=
  IsSafeReductionOn G C p0 p root v ∧
  ∀ p', IsSafeReductionOn G C p0 p' root v → ∀ x y, p x y ≤ p' x y

def simCands : List (Nat × Nat) := [(1, 3), (2, 3)]

theorem sim_safe_not_both_zero {p : Nat → Nat → Nat}
    (hsafe : IsSafeReductionOn simGame simCands unitPrice p 0 2) :
    p 1 3 ≥ 1 ∨ p 2 3 ≥ 1 := by
  apply Classical.byContradiction
  intro hboth
  have h1 : p 1 3 = 0 := by omega
  have h2 : p 2 3 = 0 := by omega
  have hp01 : p 0 1 = 1 := hsafe.2.1 0 1 (by simp [simCands])
  have hp02 : p 0 2 = 1 := hsafe.2.1 0 2 (by simp [simCands])
  have hw1 : PriceWins simGame p 2 1 0 := by
    refine PriceWins.defender rfl rfl ⟨1, by simp [simGame]⟩ (fun q hq => ?_) (fun q hq => ?_)
    · have h12 : q = 1 ∨ q = 2 := by simpa [simGame] using hq
      rcases h12 with rfl | rfl <;> omega
    · have h12 : q = 1 ∨ q = 2 := by simpa [simGame] using hq
      rcases h12 with rfl | rfl
      · exact PriceWins.atk (k := 0) (q := 3) (by simp [simGame]) (by simp [simGame])
          (PriceWins.mated rfl rfl) (by omega)
      · exact PriceWins.atk (k := 0) (q := 3) (by simp [simGame]) (by simp [simGame])
          (PriceWins.mated rfl rfl) (by omega)
  exact hsafe.2.2.2.2 1 (by decide) 2 hw1

theorem thm_46_zero1_maximal :
    IsMaximalSafeOn simGame simCands unitPrice zero1Price 0 2 := by
  refine ⟨⟨?_, ?_, sim_exact_2_unit, sim_exact_2_zero1⟩, ?_⟩
  · intro x y; by_cases h : x = 1 ∧ y = 3 <;> simp [unitPrice, zero1Price, h]
  · intro x y hnot
    have hne : ¬(x = 1 ∧ y = 3) := fun h => hnot (by simp [simCands, h.1, h.2])
    simp [unitPrice, zero1Price, hne]
  · intro p' hle hsafe' x y
    have hdisj := sim_safe_not_both_zero hsafe'
    have hp13 : p' 1 3 = 0 := by
      have := hle 1 3
      simp [zero1Price] at this
      omega
    have hp23 : p' 2 3 = 1 := by
      have := hle 2 3
      simp [zero1Price] at this
      omega
    by_cases h1 : x = 1 ∧ y = 3
    · rcases h1 with ⟨rfl, rfl⟩; simp [zero1Price, hp13]
    · by_cases h2 : x = 2 ∧ y = 3
      · rcases h2 with ⟨rfl, rfl⟩; simp [zero1Price, hp23]
      · have hnot : (x, y) ∉ simCands := by simp [simCands, h1, h2]
        have heq := hsafe'.2.1 x y hnot
        simp [unitPrice, zero1Price, h1, heq]

theorem thm_46_zero2_maximal :
    IsMaximalSafeOn simGame simCands unitPrice zero2Price 0 2 := by
  refine ⟨⟨?_, ?_, sim_exact_2_unit, sim_exact_2_zero2⟩, ?_⟩
  · intro x y; by_cases h : x = 2 ∧ y = 3 <;> simp [unitPrice, zero2Price, h]
  · intro x y hnot
    have hne : ¬(x = 2 ∧ y = 3) := fun h => hnot (by simp [simCands, h.1, h.2])
    simp [unitPrice, zero2Price, hne]
  · intro p' hle hsafe' x y
    have hdisj := sim_safe_not_both_zero hsafe'
    have hp23 : p' 2 3 = 0 := by
      have := hle 2 3
      simp [zero2Price] at this
      omega
    have hp13 : p' 1 3 = 1 := by
      have := hle 1 3
      simp [zero2Price] at this
      omega
    by_cases h2 : x = 2 ∧ y = 3
    · rcases h2 with ⟨rfl, rfl⟩; simp [zero2Price, hp23]
    · by_cases h1 : x = 1 ∧ y = 3
      · rcases h1 with ⟨rfl, rfl⟩; simp [zero2Price, hp13]
      · have hnot : (x, y) ∉ simCands := by simp [simCands, h1, h2]
        have heq := hsafe'.2.1 x y hnot
        simp [unitPrice, zero2Price, h2, heq]

theorem thm_46_no_greatest_safe_set :
    ¬ ∃ p, IsGreatestSafeOn simGame simCands unitPrice p 0 2 := by
  rintro ⟨p, hsafe, hgreat⟩
  have h1 := hgreat zero1Price thm_46_zero1_maximal.1 1 3
  have h2 := hgreat zero2Price thm_46_zero2_maximal.1 2 3
  simp [zero1Price] at h1
  simp [zero2Price] at h2
  have hdisj := sim_safe_not_both_zero hsafe
  omega

/-- Order-independent futility sufficient condition (TASK-46):
    If `u` is a non-mated defender node, `w0 ≠ w` is a sibling whose subtree is unaffected
    by zeroing `(u, w)` (as in any DAG), and `w0` is at least as hard to win as `w`
    under EVERY `p' ≤ p0`, then zeroing `(u, w)` on top of ANY `p' ≤ p0` preserves `ExactPrice` globally. -/
theorem thm_46_order_indep_futility_preservation [DecidableEq Pos]
    {p0 : Pos → Pos → Nat} {u w w0 : Pos}
    (hdef : G.turn u = Turn.def)
    (hmate : G.isMated u = false)
    (hw0_mem : w0 ∈ G.succ u)
    (hw0_ne : w0 ≠ w)
    (hdom_all : ∀ p' : Pos → Pos → Nat, (∀ x y, p' x y ≤ p0 x y) →
      ∀ b, (∃ h, PriceWins G p' h b w0) → ∃ h, PriceWins G p' h b w)
    (hdom_cost : ∀ p' : Pos → Pos → Nat, (∀ x y, p' x y ≤ p0 x y) → p' u w ≤ p' u w0)
    (hacyc : ∀ p' : Pos → Pos → Nat, (∀ x y, p' x y ≤ p0 x y) →
      let p_next := fun x y => if x = u ∧ y = w then 0 else p' x y
      ∀ q ∈ G.succ u, q ≠ w → ∀ b, (∃ h, PriceWins G p_next h b q) → ∃ h, PriceWins G p' h b q) :
    ∀ p' : Pos → Pos → Nat, (∀ x y, p' x y ≤ p0 x y) →
      let p_next := fun x y => if x = u ∧ y = w then 0 else p' x y
      (∀ s v, ExactPrice G p_next s v ↔ ExactPrice G p' s v) := by
  intro p' hle p_next
  apply thm_33_global_exact_preservation G
  · intro x y
    by_cases h : x = u ∧ y = w <;> simp [p_next, h]
  · intro x y hne
    have hnot : ¬(x = u ∧ y = w) := fun hc => hne hc.1
    simp [p_next, hnot]
  · intro b ⟨h, hw_next⟩
    cases hw_next with
    | mated _ hm =>
        rw [hmate] at hm; cases hm
    | atk hatk _ _ _ =>
        rw [hdef] at hatk; cases hatk
    | @defender h' _ _ _ _ hex hcap hall =>
        have hcost_le := hdom_cost p' hle
        have hne0 : ¬(u = u ∧ w0 = w) := fun hc => hw0_ne hc.2
        have hc0 : p' u w0 ≤ b := by
          have hc := hcap w0 hw0_mem
          simpa [p_next, hw0_ne] using hc
        have hcap' : ∀ q ∈ G.succ u, p' u q ≤ b := by
          intro q hq
          by_cases hqw : q = w
          · rw [hqw]; omega
          · have hc := hcap q hq
            simpa [p_next, hqw] using hc
        have hall_ex : ∀ q ∈ G.succ u, ∃ hq, PriceWins G p' hq (b - p' u q) q := by
          intro q hq
          by_cases hqw : q = w
          · have hw0_next : PriceWins G p_next h' (b - p' u w0) w0 := by
              have hq0 := hall w0 hw0_mem
              simpa [p_next, hw0_ne] using hq0
            rcases hacyc p' hle w0 hw0_mem hw0_ne (b - p' u w0) ⟨h', hw0_next⟩ with ⟨h0, hw0'⟩
            have hw0_lift : PriceWins G p' h0 (b - p' u w) w0 :=
              thm_23_price_wins_mono G hw0' (by omega) (fun _ _ => Nat.le_refl _)
            rcases hdom_all p' hle (b - p' u w) ⟨h0, hw0_lift⟩ with ⟨hw_h, hw_w⟩
            rw [hqw]
            exact ⟨hw_h, hw_w⟩
          · have hqq : PriceWins G p_next h' (b - p' u q) q := by
              have hq_next := hall q hq
              simpa [p_next, hqw] using hq_next
            exact hacyc p' hle q hq hqw (b - p' u q) ⟨h', hqq⟩
        have hmono : ∀ q h1 h2, h1 ≤ h2 →
            PriceWins G p' h1 (b - p' u q) q → PriceWins G p' h2 (b - p' u q) q :=
          fun q _ _ h12 hwq => price_wins_height_mono G h12 hwq
        rcases list_max_witness hmono (G.succ u) hall_ex with ⟨H, hH⟩
        exact ⟨H + 1, PriceWins.defender hdef hmate hex hcap' hH⟩

end Task46MudaaiRefinement

section Task48SakuiSoundness

/-- Counterexample showing mainline-only cook-freedom does NOT imply whole-problem
    cook-freedom (TASK-48):
    Nodes: 0(atk)->[1], 1(def)->[2, 3], 2(atk)->[4], 3(atk)->[4, 5], 4(def, mated), 5(def, mated).
    Mainline 0->1->2->4 is cook-free at every attacker node on the mainline (0 and 2),
    yet defender variation 3 has a cook (both 4 and 5 win in 1 ply). -/
def varCookGame : Game Nat where
  turn n := if n = 0 ∨ n = 2 ∨ n = 3 then Turn.atk else Turn.def
  succ n := match n with
    | 0 => [1]
    | 1 => [2, 3]
    | 2 => [4]
    | 3 => [4, 5]
    | _ => []
  isMated n := n == 4 ∨ n == 5

theorem thm_48_mainline_only_counterexample :
    WPos varCookGame 3 0 ∧
    ¬ WPos varCookGame 2 0 ∧
    CookFreeAt varCookGame 0 2 1 ∧
    CookFreeAt varCookGame 2 0 4 ∧
    (∀ m, ¬ CookFreeAt varCookGame 3 0 m) := by
  refine ⟨?_, ?_, ?_, ?_, ?_⟩
  · refine Or.inr (Or.inl ⟨rfl, 1, by simp [varCookGame], ?_⟩)
    refine Or.inr (Or.inr ⟨rfl, fun q hq => ?_⟩)
    have h23 : q = 2 ∨ q = 3 := by simpa [varCookGame] using hq
    rcases h23 with rfl | rfl
    · exact Or.inr (Or.inl ⟨rfl, 4, by simp [varCookGame], ⟨rfl, by simp [varCookGame]⟩⟩)
    · exact Or.inr (Or.inl ⟨rfl, 4, by simp [varCookGame], ⟨rfl, by simp [varCookGame]⟩⟩)
  · intro hw
    rcases hw with hw1 | ⟨_, q, hq, hwq⟩ | ⟨hdef, _⟩
    · rcases hw1 with hw0 | ⟨_, q, hq, hwq⟩ | ⟨hdef, _⟩
      · rcases hw0 with ⟨ht, _⟩; simp [varCookGame] at ht
      · have hq1 : q = 1 := by simpa [varCookGame] using hq
        subst hq1
        rcases hwq with ⟨_, hm⟩; simp [varCookGame] at hm
      · simp [varCookGame] at hdef
    · have hq1 : q = 1 := by simpa [varCookGame] using hq
      subst hq1
      rcases hwq with hw0 | ⟨hatk, _⟩ | ⟨_, hall⟩
      · rcases hw0 with ⟨_, hm⟩; simp [varCookGame] at hm
      · simp [varCookGame] at hatk
      · have h2 := hall 2 (by simp [varCookGame])
        rcases h2 with ⟨ht, _⟩; simp [varCookGame] at ht
    · simp [varCookGame] at hdef
  · refine ⟨rfl, by simp [varCookGame], ?_, ?_⟩
    · refine Or.inr (Or.inr ⟨rfl, fun q hq => ?_⟩)
      have h23 : q = 2 ∨ q = 3 := by simpa [varCookGame] using hq
      rcases h23 with rfl | rfl
      · exact Or.inr (Or.inl ⟨rfl, 4, by simp [varCookGame], ⟨rfl, by simp [varCookGame]⟩⟩)
      · exact Or.inr (Or.inl ⟨rfl, 4, by simp [varCookGame], ⟨rfl, by simp [varCookGame]⟩⟩)
    · intro m' hm' hne
      have : m' = 1 := by simpa [varCookGame] using hm'
      exact absurd this hne
  · refine ⟨rfl, by simp [varCookGame], ⟨rfl, by simp [varCookGame]⟩, ?_⟩
    intro m' hm' hne
    have : m' = 4 := by simpa [varCookGame] using hm'
    exact absurd this hne
  · intro m ⟨_, hm, _, hno⟩
    have hm45 : m = 4 ∨ m = 5 := by simpa [varCookGame] using hm
    rcases hm45 with rfl | rfl
    · exact hno 5 (by simp [varCookGame]) (by decide) ⟨rfl, by simp [varCookGame]⟩
    · exact hno 4 (by simp [varCookGame]) (by decide) ⟨rfl, by simp [varCookGame]⟩

/-- Strengthening of `sakui.cert.v1` soundness (TASK-48):
    Combined upper-bound + lower-bound (`U - 1`) + `CookFreeAt` uniquely pins the
    shortest mate length `v + 1` and the unique shortest attacker move at `root`. -/
theorem thm_48_sakui_bundle_soundness {Pos : Type} (G : Game Pos)
    {root m_sakui : Pos} {v : Nat}
    (hshort : ShortestPos G root (v + 1))
    (hcook : CookFreeAt G root v m_sakui) :
    (∀ n, ShortestPos G root n → n = v + 1) ∧
    (∀ m' ∈ G.succ root, WPos G v m' → m' = m_sakui) := by
  refine ⟨fun n hn => thm_34_shortest_pos_unique G hn hshort, fun m' hm' hw' => ?_⟩
  exact Classical.byContradiction fun hne => hcook.2.2.2 m' hm' hne hw'

end Task48SakuiSoundness

section Task49BridgeBisim

/-- Minimal bisimulation obligations connecting two `ShogiRulesetBridge` implementations
    (e.g., pure specification `B1` and concrete C++/Rust implementation `B2`, TASK-49). -/
structure BridgeBisim {S1 M1 S2 M2 : Type}
    (B1 : ShogiRulesetBridge S1 M1) (B2 : ShogiRulesetBridge S2 M2)
    (R : S1 → S2 → Prop) : Prop where
  turn_eq : ∀ s1 s2, R s1 s2 → B1.turn s1 = B2.turn s2
  check_eq : ∀ s1 s2, R s1 s2 → B1.isInCheck s1 Turn.def = B2.isInCheck s2 Turn.def
  atk_fwd : ∀ s1 s2, R s1 s2 → B1.turn s1 = Turn.atk →
    ∀ m1 ∈ B1.legalChecks s1, ∃ m2 ∈ B2.legalChecks s2, R (B1.applyMove s1 m1) (B2.applyMove s2 m2)
  atk_bwd : ∀ s1 s2, R s1 s2 → B1.turn s1 = Turn.atk →
    ∀ m2 ∈ B2.legalChecks s2, ∃ m1 ∈ B1.legalChecks s1, R (B1.applyMove s1 m1) (B2.applyMove s2 m2)
  def_fwd : ∀ s1 s2, R s1 s2 → B1.turn s1 = Turn.def →
    ∀ m1 ∈ B1.legalEvasions s1, ∃ m2 ∈ B2.legalEvasions s2, R (B1.applyMove s1 m1) (B2.applyMove s2 m2)
  def_bwd : ∀ s1 s2, R s1 s2 → B1.turn s1 = Turn.def →
    ∀ m2 ∈ B2.legalEvasions s2, ∃ m1 ∈ B1.legalEvasions s1, R (B1.applyMove s1 m1) (B2.applyMove s2 m2)

theorem thm_49_bridge_bisim_wpos {S1 M1 S2 M2 : Type}
    (B1 : ShogiRulesetBridge S1 M1) (B2 : ShogiRulesetBridge S2 M2)
    (R : S1 → S2 → Prop) (hb : BridgeBisim B1 B2 R) :
    ∀ d s1 s2, R s1 s2 → (WPos B1.toGame d s1 ↔ WPos B2.toGame d s2) := by
  intro d
  induction d with
  | zero =>
      intro s1 s2 hR
      constructor
      · intro ⟨ht, hm⟩
        change B1.turn s1 = Turn.def at ht
        rw [thm_40_bridge_mated_iff] at hm
        have hteq := hb.turn_eq s1 s2 hR
        have hceq := hb.check_eq s1 s2 hR
        refine ⟨hteq.symm.trans ht, (thm_40_bridge_mated_iff B2 s2).mpr ⟨hteq.symm.trans ht, hceq.symm.trans hm.2.1, ?_⟩⟩
        cases hlist : B2.legalEvasions s2 with
        | nil => rfl
        | cons m2 _ =>
            have hm2 : m2 ∈ B2.legalEvasions s2 := by simp [hlist]
            rcases hb.def_bwd s1 s2 hR ht m2 hm2 with ⟨m1, hm1, _⟩
            rw [hm.2.2] at hm1
            cases hm1
      · intro ⟨ht, hm⟩
        change B2.turn s2 = Turn.def at ht
        rw [thm_40_bridge_mated_iff] at hm
        have hteq := hb.turn_eq s1 s2 hR
        have hceq := hb.check_eq s1 s2 hR
        refine ⟨hteq.trans ht, (thm_40_bridge_mated_iff B1 s1).mpr ⟨hteq.trans ht, hceq.trans hm.2.1, ?_⟩⟩
        cases hlist : B1.legalEvasions s1 with
        | nil => rfl
        | cons m1 _ =>
            have hm1 : m1 ∈ B1.legalEvasions s1 := by simp [hlist]
            rcases hb.def_fwd s1 s2 hR (hteq.trans ht) m1 hm1 with ⟨m2, hm2, _⟩
            rw [hm.2.2] at hm2
            cases hm2
  | succ d ih =>
      intro s1 s2 hR
      have hteq := hb.turn_eq s1 s2 hR
      constructor
      · intro hw
        rcases hw with h0 | ⟨hatk, q1, hq1, hwq1⟩ | ⟨hdef, hall⟩
        · exact Or.inl ((ih s1 s2 hR).mp h0)
        · change B1.turn s1 = Turn.atk at hatk
          simp only [ShogiRulesetBridge.toGame] at hq1
          rw [hatk] at hq1
          simp only [List.mem_map] at hq1
          rcases hq1 with ⟨m1, hm1, rfl⟩
          rcases hb.atk_fwd s1 s2 hR hatk m1 hm1 with ⟨m2, hm2, hR'⟩
          refine Or.inr (Or.inl ⟨hteq.symm.trans hatk, B2.applyMove s2 m2, ?_, (ih _ _ hR').mp hwq1⟩)
          simp only [ShogiRulesetBridge.toGame]
          rw [hteq.symm.trans hatk]
          exact List.mem_map.mpr ⟨m2, hm2, rfl⟩
        · change B1.turn s1 = Turn.def at hdef
          refine Or.inr (Or.inr ⟨hteq.symm.trans hdef, fun q2 hq2 => ?_⟩)
          simp only [ShogiRulesetBridge.toGame] at hq2
          rw [hteq.symm.trans hdef] at hq2
          simp only [List.mem_map] at hq2
          rcases hq2 with ⟨m2, hm2, rfl⟩
          rcases hb.def_bwd s1 s2 hR hdef m2 hm2 with ⟨m1, hm1, hR'⟩
          refine (ih _ _ hR').mp (hall (B1.applyMove s1 m1) ?_)
          simp only [ShogiRulesetBridge.toGame]
          rw [hdef]
          exact List.mem_map.mpr ⟨m1, hm1, rfl⟩
      · intro hw
        rcases hw with h0 | ⟨hatk, q2, hq2, hwq2⟩ | ⟨hdef, hall⟩
        · exact Or.inl ((ih s1 s2 hR).mpr h0)
        · change B2.turn s2 = Turn.atk at hatk
          simp only [ShogiRulesetBridge.toGame] at hq2
          rw [hatk] at hq2
          simp only [List.mem_map] at hq2
          rcases hq2 with ⟨m2, hm2, rfl⟩
          rcases hb.atk_bwd s1 s2 hR (hteq.trans hatk) m2 hm2 with ⟨m1, hm1, hR'⟩
          refine Or.inr (Or.inl ⟨hteq.trans hatk, B1.applyMove s1 m1, ?_, (ih _ _ hR').mpr hwq2⟩)
          simp only [ShogiRulesetBridge.toGame]
          rw [hteq.trans hatk]
          exact List.mem_map.mpr ⟨m1, hm1, rfl⟩
        · change B2.turn s2 = Turn.def at hdef
          refine Or.inr (Or.inr ⟨hteq.trans hdef, fun q1 hq1 => ?_⟩)
          simp only [ShogiRulesetBridge.toGame] at hq1
          rw [hteq.trans hdef] at hq1
          simp only [List.mem_map] at hq1
          rcases hq1 with ⟨m1, hm1, rfl⟩
          rcases hb.def_fwd s1 s2 hR (hteq.trans hdef) m1 hm1 with ⟨m2, hm2, hR'⟩
          refine (ih _ _ hR').mpr (hall (B2.applyMove s2 m2) ?_)
          simp only [ShogiRulesetBridge.toGame]
          rw [hdef]
          exact List.mem_map.mpr ⟨m2, hm2, rfl⟩

theorem thm_49_bridge_bisim_root_hist {S1 M1 S2 M2 : Type}
    (B1 : ShogiRulesetBridge S1 M1) (B2 : ShogiRulesetBridge S2 M2)
    (R : S1 → S2 → Prop) (hb : BridgeBisim B1 B2 R) :
    ∀ d s1 s2, R s1 s2 → (WHistB B1.toGame d s1 [] ↔ WHistB B2.toGame d s2 []) := by
  intro d s1 s2 hR
  exact (root_equiv_empty B1.toGame d s1).symm.trans
    ((thm_49_bridge_bisim_wpos B1 B2 R hb d s1 s2 hR).trans (root_equiv_empty B2.toGame d s2))

end Task49BridgeBisim

#print axioms thm_46_zero1_maximal
#print axioms thm_46_zero2_maximal
#print axioms thm_46_no_greatest_safe_set
#print axioms thm_46_order_indep_futility_preservation
#print axioms thm_48_mainline_only_counterexample
#print axioms thm_48_sakui_bundle_soundness
#print axioms thm_49_bridge_bisim_wpos
#print axioms thm_49_bridge_bisim_root_hist

section Task58ShogiBridgeDecomposition

/-- Decomposed obligations corresponding to ASM-BRIDGE-01..04 (TASK-58):
    Separates legal-move generation (`ASM-BRIDGE-01`), terminal/check equivalence
    (`ASM-BRIDGE-02`), and state-transition correspondence (`ASM-BRIDGE-03`). -/
structure DecomposedBridgeObligations {S1 M1 S2 M2 : Type}
    (B1 : ShogiRulesetBridge S1 M1) (B2 : ShogiRulesetBridge S2 M2)
    (R : S1 → S2 → Prop) : Prop where
  /-- ASM-BRIDGE-02: turn & check predicate agreement -/
  turn_eq : ∀ s1 s2, R s1 s2 → B1.turn s1 = B2.turn s2
  check_eq : ∀ s1 s2, R s1 s2 → B1.isInCheck s1 Turn.def = B2.isInCheck s2 Turn.def
  /-- ASM-BRIDGE-01: legal check & evasion set bi-simulation -/
  checks_fwd : ∀ s1 s2, R s1 s2 → B1.turn s1 = Turn.atk →
    ∀ m1 ∈ B1.legalChecks s1, ∃ m2 ∈ B2.legalChecks s2, R (B1.applyMove s1 m1) (B2.applyMove s2 m2)
  checks_bwd : ∀ s1 s2, R s1 s2 → B1.turn s1 = Turn.atk →
    ∀ m2 ∈ B2.legalChecks s2, ∃ m1 ∈ B1.legalChecks s1, R (B1.applyMove s1 m1) (B2.applyMove s2 m2)
  evasions_fwd : ∀ s1 s2, R s1 s2 → B1.turn s1 = Turn.def →
    ∀ m1 ∈ B1.legalEvasions s1, ∃ m2 ∈ B2.legalEvasions s2, R (B1.applyMove s1 m1) (B2.applyMove s2 m2)
  evasions_bwd : ∀ s1 s2, R s1 s2 → B1.turn s1 = Turn.def →
    ∀ m2 ∈ B2.legalEvasions s2, ∃ m1 ∈ B1.legalEvasions s1, R (B1.applyMove s1 m1) (B2.applyMove s2 m2)

theorem thm_58_decomposed_implies_bisim {S1 M1 S2 M2 : Type}
    (B1 : ShogiRulesetBridge S1 M1) (B2 : ShogiRulesetBridge S2 M2)
    (R : S1 → S2 → Prop) (h : DecomposedBridgeObligations B1 B2 R) :
    BridgeBisim B1 B2 R where
  turn_eq := h.turn_eq
  check_eq := h.check_eq
  atk_fwd := h.checks_fwd
  atk_bwd := h.checks_bwd
  def_fwd := h.evasions_fwd
  def_bwd := h.evasions_bwd

theorem thm_58_decomposed_wpos_equiv {S1 M1 S2 M2 : Type}
    (B1 : ShogiRulesetBridge S1 M1) (B2 : ShogiRulesetBridge S2 M2)
    (R : S1 → S2 → Prop) (h : DecomposedBridgeObligations B1 B2 R) :
    ∀ d s1 s2, R s1 s2 → (WPos B1.toGame d s1 ↔ WPos B2.toGame d s2) :=
  thm_49_bridge_bisim_wpos B1 B2 R (thm_58_decomposed_implies_bisim B1 B2 R h)

theorem thm_58_decomposed_hist_equiv {S1 M1 S2 M2 : Type}
    (B1 : ShogiRulesetBridge S1 M1) (B2 : ShogiRulesetBridge S2 M2)
    (R : S1 → S2 → Prop) (h : DecomposedBridgeObligations B1 B2 R) :
    ∀ d s1 s2, R s1 s2 → (WHistB B1.toGame d s1 [] ↔ WHistB B2.toGame d s2 []) :=
  thm_49_bridge_bisim_root_hist B1 B2 R (thm_58_decomposed_implies_bisim B1 B2 R h)

/-- PRE-03a Piece Conservation under drop (ASM-BRIDGE-03):
    Moving 1 piece from hand to board preserves `boardCount + atkHand + defHand`. -/
theorem thm_58_piece_conservation_drop (boardCount handCount oppHand total : Nat)
    (hcons : boardCount + handCount + oppHand = total)
    (hpos : handCount ≥ 1) :
    (boardCount + 1) + (handCount - 1) + oppHand = total := by
  omega

/-- PRE-03a Piece Conservation under capture (ASM-BRIDGE-03):
    Removing 1 opponent piece from board and adding 1 to mover's hand preserves total. -/
theorem thm_58_piece_conservation_capture (boardCount handCount oppHand total : Nat)
    (hcons : boardCount + handCount + oppHand = total)
    (hboard : boardCount ≥ 1) :
    (boardCount - 1) + (handCount + 1) + oppHand = total := by
  omega

/-- Uchifuzume Filter Specification (ASM-BRIDGE-01 / OBL-B01d):
    A pseudo-check `m` is removed by `uchifuzume == FORBIDDEN` iff `isDropPawn m ∧ isMatedNext m`.
    Non-mating pawn drops are preserved. -/
theorem thm_58_uchifuzume_filter_sound (isDropPawn isMatedNext : Bool) :
    (isDropPawn = true → isMatedNext = false → !(isDropPawn && isMatedNext) = true) ∧
    (isDropPawn = true → isMatedNext = true → !(isDropPawn && isMatedNext) = false) := by
  constructor
  · intro hp hm; simp [hp, hm]
  · intro hp hm; simp [hp, hm]

end Task58ShogiBridgeDecomposition

#print axioms thm_58_decomposed_implies_bisim
#print axioms thm_58_decomposed_wpos_equiv
#print axioms thm_58_decomposed_hist_equiv
#print axioms thm_58_piece_conservation_drop
#print axioms thm_58_piece_conservation_capture
#print axioms thm_58_uchifuzume_filter_sound

section Task61GeometricVerification

inductive ShogiColor | black | white
deriving DecidableEq, Repr

inductive ShogiPieceType
  | none | pawn | lance | knight | silver | gold | bishop | rook | king
  | proPawn | proLance | proKnight | proSilver | horse | dragon
deriving DecidableEq, Repr

/-- Exact C++ DX[8] from `src/proof/verifier.cpp` -/
def dirDx : Fin 8 → Int
  | ⟨0, _⟩ => 0
  | ⟨1, _⟩ => 1
  | ⟨2, _⟩ => 1
  | ⟨3, _⟩ => 1
  | ⟨4, _⟩ => 0
  | ⟨5, _⟩ => -1
  | ⟨6, _⟩ => -1
  | ⟨7, _⟩ => -1

/-- Exact C++ DY[8] from `src/proof/verifier.cpp` -/
def dirDy : Fin 8 → Int
  | ⟨0, _⟩ => -1
  | ⟨1, _⟩ => -1
  | ⟨2, _⟩ => 0
  | ⟨3, _⟩ => 1
  | ⟨4, _⟩ => 1
  | ⟨5, _⟩ => 1
  | ⟨6, _⟩ => 0
  | ⟨7, _⟩ => -1

/-- Opposite direction `(d + 4) & 7` used by `is_square_attacked_naive` -/
def oppDir (d : Fin 8) : Fin 8 := ⟨(d.val + 4) % 8, by omega⟩

theorem thm_61_opp_dir_neg (d : Fin 8) :
    dirDx (oppDir d) = - dirDx d ∧
    dirDy (oppDir d) = - dirDy d ∧
    oppDir (oppDir d) = d := by
  rcases d with ⟨d, hd⟩
  match d with
  | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 => decide +revert
  | _ + 8 => omega

/-- Exact C++ `STEP_MASK[2][15]` from `src/proof/verifier.cpp` -/
def cppStepMask : ShogiColor → ShogiPieceType → Nat
  | .black, .none      => 0x00
  | .black, .pawn      => 0x01
  | .black, .lance     => 0x00
  | .black, .knight    => 0x00
  | .black, .silver    => 0xAB
  | .black, .gold      => 0xD7
  | .black, .bishop    => 0x00
  | .black, .rook      => 0x00
  | .black, .king      => 0xFF
  | .black, .proPawn   => 0xD7
  | .black, .proLance  => 0xD7
  | .black, .proKnight => 0xD7
  | .black, .proSilver => 0xD7
  | .black, .horse     => 0x55
  | .black, .dragon    => 0xAA
  | .white, .none      => 0x00
  | .white, .pawn      => 0x10
  | .white, .lance     => 0x00
  | .white, .knight    => 0x00
  | .white, .silver    => 0xBA
  | .white, .gold      => 0x7D
  | .white, .bishop    => 0x00
  | .white, .rook      => 0x00
  | .white, .king      => 0xFF
  | .white, .proPawn   => 0x7D
  | .white, .proLance  => 0x7D
  | .white, .proKnight => 0x7D
  | .white, .proSilver => 0x7D
  | .white, .horse     => 0x55
  | .white, .dragon    => 0xAA

/-- Exact C++ `SLIDE_MASK[2][15]` from `src/proof/verifier.cpp` -/
def cppSlideMask : ShogiColor → ShogiPieceType → Nat
  | .black, .none      => 0x00
  | .black, .pawn      => 0x00
  | .black, .lance     => 0x01
  | .black, .knight    => 0x00
  | .black, .silver    => 0x00
  | .black, .gold      => 0x00
  | .black, .bishop    => 0xAA
  | .black, .rook      => 0x55
  | .black, .king      => 0x00
  | .black, .proPawn   => 0x00
  | .black, .proLance  => 0x00
  | .black, .proKnight => 0x00
  | .black, .proSilver => 0x00
  | .black, .horse     => 0xAA
  | .black, .dragon    => 0x55
  | .white, .none      => 0x00
  | .white, .pawn      => 0x00
  | .white, .lance     => 0x10
  | .white, .knight    => 0x00
  | .white, .silver    => 0x00
  | .white, .gold      => 0x00
  | .white, .bishop    => 0xAA
  | .white, .rook      => 0x55
  | .white, .king      => 0x00
  | .white, .proPawn   => 0x00
  | .white, .proLance  => 0x00
  | .white, .proKnight => 0x00
  | .white, .proSilver => 0x00
  | .white, .horse     => 0xAA
  | .white, .dragon    => 0x55

def cppHasStep (c : ShogiColor) (pt : ShogiPieceType) (d : Fin 8) : Bool :=
  (((cppStepMask c pt) >>> d.val) &&& 1) == 1

def cppHasSlide (c : ShogiColor) (pt : ShogiPieceType) (d : Fin 8) : Bool :=
  (((cppSlideMask c pt) >>> d.val) &&& 1) == 1

/-- Pure 9x9 coordinate-geometry predicates (no bitmasks) -/
def fwdDy : ShogiColor → Int
  | .black => -1
  | .white => 1

def isCardUnit (dx dy : Int) : Bool :=
  (dx == 0 && (dy == 1 || dy == -1)) || (dy == 0 && (dx == 1 || dx == -1))

def isDiagUnit (dx dy : Int) : Bool :=
  (dx == 1 || dx == -1) && (dy == 1 || dy == -1)

def geoCanStep (c : ShogiColor) (pt : ShogiPieceType) (dx dy : Int) : Bool :=
  match pt with
  | .pawn => dx == 0 && dy == fwdDy c
  | .silver => isDiagUnit dx dy || (dx == 0 && dy == fwdDy c)
  | .gold | .proPawn | .proLance | .proKnight | .proSilver =>
      isCardUnit dx dy || (isDiagUnit dx dy && dy == fwdDy c)
  | .king => isCardUnit dx dy || isDiagUnit dx dy
  | .horse => isCardUnit dx dy
  | .dragon => isDiagUnit dx dy
  | _ => false

def geoCanSlide (c : ShogiColor) (pt : ShogiPieceType) (dx dy : Int) : Bool :=
  match pt with
  | .lance => dx == 0 && dy == fwdDy c
  | .bishop | .horse => isDiagUnit dx dy
  | .rook | .dragon => isCardUnit dx dy
  | _ => false

/-- Equivalence of `STEP_MASK` and coordinate geometry across all 240 `(color, piece, dir)` cases -/
theorem thm_61_step_mask_equiv_geo (c : ShogiColor) (pt : ShogiPieceType) (d : Fin 8) :
    cppHasStep c pt d = geoCanStep c pt (dirDx d) (dirDy d) := by
  rcases d with ⟨d, hd⟩
  cases c <;> cases pt <;> (
    match d with
    | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 => decide +revert
    | _ + 8 => omega)

/-- Equivalence of `SLIDE_MASK` and coordinate geometry across all 240 `(color, piece, dir)` cases -/
theorem thm_61_slide_mask_equiv_geo (c : ShogiColor) (pt : ShogiPieceType) (d : Fin 8) :
    cppHasSlide c pt d = geoCanSlide c pt (dirDx d) (dirDy d) := by
  rcases d with ⟨d, hd⟩
  cases c <;> cases pt <;> (
    match d with
    | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 => decide +revert
    | _ + 8 => omega)

/-- Forward ray-clear predicate for intermediate squares `1 .. k-1` along `(dx, dy)` -/
def rayClear (occ : Int → Int → Bool) (sx sy dx dy : Int) (k : Nat) : Bool :=
  (List.range k).all fun idx =>
    if idx == 0 then true else !occ (sx + Int.ofNat idx * dx) (sy + Int.ofNat idx * dy)

/-- Ray-blocker symmetry between move generation `(sx, sy) -> (tx, ty)` along `d`
    and attack scan `(tx, ty) -> (sx, sy)` along `oppDir d` -/
theorem thm_61_attack_ray_symmetry (occ : Int → Int → Bool)
    (sx sy : Int) (d : Fin 8) (k : Nat) (_hk : k ≥ 1) :
    let dx := dirDx d
    let dy := dirDy d
    let tx := sx + Int.ofNat k * dx
    let ty := sy + Int.ofNat k * dy
    (rayClear occ sx sy dx dy k = true ↔
     rayClear occ tx ty (dirDx (oppDir d)) (dirDy (oppDir d)) k = true) := by
  intro dx dy tx ty
  rcases thm_61_opp_dir_neg d with ⟨hdx, hdy, _⟩
  simp only [rayClear, List.all_eq_true, List.mem_range]
  constructor
  · intro h j hj
    by_cases hj0 : j = 0
    · simp [hj0]
    · have hj_lt : j < k := hj
      have hkj_pos : 0 < k - j ∧ k - j < k := by omega
      have hf := h (k - j) hkj_pos.2
      have hne : (k - j == 0) = false := by
        simp only [beq_eq_false_iff_ne, ne_eq]
        omega
      simp only [hne, Bool.false_eq_true, ↓reduceIte] at hf
      have hj_ne : (j == 0) = false := by
        simp only [beq_eq_false_iff_ne, ne_eq]
        exact hj0
      simp only [hj_ne, Bool.false_eq_true, ↓reduceIte]
      have hx : tx + Int.ofNat j * dirDx (oppDir d) = sx + Int.ofNat (k - j) * dx := by
        rw [hdx]
        have hk_eq : (k : Int) = ((k - j : Nat) : Int) + (j : Int) := by omega
        have hmul : (k : Int) * dirDx d = ((k - j : Nat) : Int) * dirDx d + (j : Int) * dirDx d := by
          rw [hk_eq, Int.add_mul]
        dsimp only [tx, dx, Int.ofNat_eq_natCast]
        rw [Int.mul_neg]
        omega
      have hy : ty + Int.ofNat j * dirDy (oppDir d) = sy + Int.ofNat (k - j) * dy := by
        rw [hdy]
        have hk_eq : (k : Int) = ((k - j : Nat) : Int) + (j : Int) := by omega
        have hmul : (k : Int) * dirDy d = ((k - j : Nat) : Int) * dirDy d + (j : Int) * dirDy d := by
          rw [hk_eq, Int.add_mul]
        dsimp only [ty, dy, Int.ofNat_eq_natCast]
        rw [Int.mul_neg]
        omega
      rw [hx, hy]
      exact hf
  · intro h j hj
    by_cases hj0 : j = 0
    · simp [hj0]
    · have hj_lt : j < k := hj
      have hkj_pos : 0 < k - j ∧ k - j < k := by omega
      have hb := h (k - j) hkj_pos.2
      have hne : (k - j == 0) = false := by
        simp only [beq_eq_false_iff_ne, ne_eq]
        omega
      simp only [hne, Bool.false_eq_true, ↓reduceIte] at hb
      have hj_ne : (j == 0) = false := by
        simp only [beq_eq_false_iff_ne, ne_eq]
        exact hj0
      simp only [hj_ne, Bool.false_eq_true, ↓reduceIte]
      have hx : tx + Int.ofNat (k - j) * dirDx (oppDir d) = sx + Int.ofNat j * dx := by
        rw [hdx]
        have hk_eq : (k : Int) = ((k - j : Nat) : Int) + (j : Int) := by omega
        have hmul : (k : Int) * dirDx d = ((k - j : Nat) : Int) * dirDx d + (j : Int) * dirDx d := by
          rw [hk_eq, Int.add_mul]
        dsimp only [tx, dx, Int.ofNat_eq_natCast]
        rw [Int.mul_neg]
        omega
      have hy : ty + Int.ofNat (k - j) * dirDy (oppDir d) = sy + Int.ofNat j * dy := by
        rw [hdy]
        have hk_eq : (k : Int) = ((k - j : Nat) : Int) + (j : Int) := by omega
        have hmul : (k : Int) * dirDy d = ((k - j : Nat) : Int) * dirDy d + (j : Int) * dirDy d := by
          rw [hk_eq, Int.add_mul]
        dsimp only [ty, dy, Int.ofNat_eq_natCast]
        rw [Int.mul_neg]
        omega
      rw [← hx, ← hy]
      exact hb

end Task61GeometricVerification

#print axioms thm_61_opp_dir_neg
#print axioms thm_61_step_mask_equiv_geo
#print axioms thm_61_slide_mask_equiv_geo
#print axioms thm_61_attack_ray_symmetry

section Task62BoardKeyAndSfen

def ShogiPieceType.toNat : ShogiPieceType → Nat
  | .none      => 0
  | .pawn      => 1
  | .lance     => 2
  | .knight    => 3
  | .silver    => 4
  | .gold      => 5
  | .bishop    => 6
  | .rook      => 7
  | .king      => 8
  | .proPawn   => 9
  | .proLance  => 10
  | .proKnight => 11
  | .proSilver => 12
  | .horse     => 13
  | .dragon    => 14

def natToPieceType : Nat → Option ShogiPieceType
  | 1  => some .pawn
  | 2  => some .lance
  | 3  => some .knight
  | 4  => some .silver
  | 5  => some .gold
  | 6  => some .bishop
  | 7  => some .rook
  | 8  => some .king
  | 9  => some .proPawn
  | 10 => some .proLance
  | 11 => some .proKnight
  | 12 => some .proSilver
  | 13 => some .horse
  | 14 => some .dragon
  | _  => Option.none

/-- C++ `make_piece(c, pt)` encoding: bit 4 = color, bits 0..3 = pt -/
def encodePiece (c : ShogiColor) (pt : ShogiPieceType) : Nat :=
  if pt == .none then 0 else (match c with | .black => 0 | .white => 16) + pt.toNat

def decodePiece (code : Nat) : Option (ShogiColor × ShogiPieceType) :=
  if code == 0 || code ≥ 32 then Option.none
  else
    let c := if code / 16 == 0 then ShogiColor.black else ShogiColor.white
    (natToPieceType (code % 16)).map fun pt => (c, pt)

theorem thm_62_piece_roundtrip (c : ShogiColor) (pt : ShogiPieceType) (hne : pt ≠ .none) :
    decodePiece (encodePiece c pt) = some (c, pt) := by
  cases c <;> cases pt <;> simp at hne <;> decide

theorem thm_62_piece_injective (c1 c2 : ShogiColor) (pt1 pt2 : ShogiPieceType)
    (h1 : pt1 ≠ .none) (h2 : pt2 ≠ .none)
    (heq : encodePiece c1 pt1 = encodePiece c2 pt2) :
    c1 = c2 ∧ pt1 = pt2 := by
  have hdec := congrArg decodePiece heq
  rw [thm_62_piece_roundtrip c1 pt1 h1, thm_62_piece_roundtrip c2 pt2 h2] at hdec
  injection hdec with hpair
  injection hpair with hc hpt
  exact ⟨hc, hpt⟩

/-- SFEN piece token encoding & decoding round-trip -/
def sfenEncodePiece (c : ShogiColor) (pt : ShogiPieceType) : Option String :=
  match c, pt with
  | _, .none => Option.none
  | .black, .pawn => some "P"
  | .black, .lance => some "L"
  | .black, .knight => some "N"
  | .black, .silver => some "S"
  | .black, .gold => some "G"
  | .black, .bishop => some "B"
  | .black, .rook => some "R"
  | .black, .king => some "K"
  | .black, .proPawn => some "+P"
  | .black, .proLance => some "+L"
  | .black, .proKnight => some "+N"
  | .black, .proSilver => some "+S"
  | .black, .horse => some "+B"
  | .black, .dragon => some "+R"
  | .white, .pawn => some "p"
  | .white, .lance => some "l"
  | .white, .knight => some "n"
  | .white, .silver => some "s"
  | .white, .gold => some "g"
  | .white, .bishop => some "b"
  | .white, .rook => some "r"
  | .white, .king => some "k"
  | .white, .proPawn => some "+p"
  | .white, .proLance => some "+l"
  | .white, .proKnight => some "+n"
  | .white, .proSilver => some "+s"
  | .white, .horse => some "+b"
  | .white, .dragon => some "+r"

def sfenDecodePiece : String → Option (ShogiColor × ShogiPieceType)
  | "P"  => some (.black, .pawn)
  | "L"  => some (.black, .lance)
  | "N"  => some (.black, .knight)
  | "S"  => some (.black, .silver)
  | "G"  => some (.black, .gold)
  | "B"  => some (.black, .bishop)
  | "R"  => some (.black, .rook)
  | "K"  => some (.black, .king)
  | "+P" => some (.black, .proPawn)
  | "+L" => some (.black, .proLance)
  | "+N" => some (.black, .proKnight)
  | "+S" => some (.black, .proSilver)
  | "+B" => some (.black, .horse)
  | "+R" => some (.black, .dragon)
  | "p"  => some (.white, .pawn)
  | "l"  => some (.white, .lance)
  | "n"  => some (.white, .knight)
  | "s"  => some (.white, .silver)
  | "g"  => some (.white, .gold)
  | "b"  => some (.white, .bishop)
  | "r"  => some (.white, .rook)
  | "k"  => some (.white, .king)
  | "+p" => some (.white, .proPawn)
  | "+l" => some (.white, .proLance)
  | "+n" => some (.white, .proKnight)
  | "+s" => some (.white, .proSilver)
  | "+b" => some (.white, .horse)
  | "+r" => some (.white, .dragon)
  | _    => Option.none

theorem thm_62_sfen_token_roundtrip (c : ShogiColor) (pt : ShogiPieceType) (hne : pt ≠ .none) :
    (sfenEncodePiece c pt).bind sfenDecodePiece = some (c, pt) := by
  cases c <;> cases pt <;> simp at hne <;> decide

theorem thm_62_sfen_token_injective (c1 c2 : ShogiColor) (pt1 pt2 : ShogiPieceType) (s : String)
    (h1 : pt1 ≠ .none) (h2 : pt2 ≠ .none)
    (e1 : sfenEncodePiece c1 pt1 = some s) (e2 : sfenEncodePiece c2 pt2 = some s) :
    c1 = c2 ∧ pt1 = pt2 := by
  have d1 := thm_62_sfen_token_roundtrip c1 pt1 h1
  have d2 := thm_62_sfen_token_roundtrip c2 pt2 h2
  rw [e1] at d1
  rw [e2] at d2
  simp only [Option.bind_some] at d1 d2
  rw [d1] at d2
  injection d2 with hpair
  injection hpair with hc hpt
  exact ⟨hc, hpt⟩

/-- Abstract `ExactBoardKey` representation (`board[81]`, `black_hand[8]`, `white_hand[8]`, `turn`) -/
@[ext]
structure BoardKeySpec where
  board : Fin 81 → Nat
  blackHand : Fin 8 → Nat
  whiteHand : Fin 8 → Nat
  turn : Turn

def IsValidBoardCell (v : Nat) : Prop :=
  v = 0 ∨ (decodePiece v).isSome

def normalizeCell (v : Nat) : Nat :=
  if (decodePiece v).isSome then v else 0

def normalizeKey (k : BoardKeySpec) : BoardKeySpec where
  board i := normalizeCell (k.board i)
  blackHand i := if i.val = 0 then 0 else k.blackHand i
  whiteHand i := if i.val = 0 then 0 else k.whiteHand i
  turn := k.turn

def IsNormalizedKey (k : BoardKeySpec) : Prop :=
  (∀ i : Fin 81, IsValidBoardCell (k.board i)) ∧
  k.blackHand ⟨0, by decide⟩ = 0 ∧
  k.whiteHand ⟨0, by decide⟩ = 0

theorem normalizeCell_idempotent (v : Nat) :
    normalizeCell (normalizeCell v) = normalizeCell v := by
  unfold normalizeCell
  cases h : decodePiece v with
  | none => simp [decodePiece]
  | some p => simp [h]

theorem thm_62_normalize_idempotent (k : BoardKeySpec) :
    normalizeKey (normalizeKey k) = normalizeKey k := by
  ext i
  · exact normalizeCell_idempotent (k.board i)
  · simp only [normalizeKey]; split <;> simp_all
  · simp only [normalizeKey]; split <;> simp_all
  · rfl

theorem thm_62_normalized_ext (k1 k2 : BoardKeySpec)
    (hn1 : IsNormalizedKey k1) (hn2 : IsNormalizedKey k2)
    (hb : ∀ i : Fin 81, k1.board i = k2.board i)
    (hbh : ∀ i : Fin 8, 1 ≤ i.val → k1.blackHand i = k2.blackHand i)
    (hwh : ∀ i : Fin 8, 1 ≤ i.val → k1.whiteHand i = k2.whiteHand i)
    (ht : k1.turn = k2.turn) :
    k1 = k2 := by
  ext i
  · exact hb i
  · by_cases hi : i.val = 0
    · have hi0 : i = ⟨0, by decide⟩ := Fin.ext hi
      rw [hi0, hn1.2.1, hn2.2.1]
    · exact hbh i (by omega)
  · by_cases hi : i.val = 0
    · have hi0 : i = ⟨0, by decide⟩ := Fin.ext hi
      rw [hi0, hn1.2.2, hn2.2.2]
    · exact hwh i (by omega)
  · exact ht

end Task62BoardKeyAndSfen

#print axioms thm_62_piece_roundtrip
#print axioms thm_62_piece_injective
#print axioms thm_62_sfen_token_roundtrip
#print axioms thm_62_sfen_token_injective
#print axioms thm_62_normalize_idempotent
#print axioms thm_62_normalized_ext

section Task63UchifuzumeCompleteness

/-- 2-tier well-founded model of `verifier.cpp` check/evasion generation:
    Tier 0 (`tier0Evasions`) only calls `pseudoEvasions` and `isInCheckAfter` (no recursion).
    Tier 1 (`tier1Checks`) filters pseudo-checks by `isInCheckAfter` and, when `forbidUchifuzume = true`,
    excludes pawn drops whose `tier0Evasions` list is empty. -/
def tier0Evasions {State : Type}
    (isInCheckAfter : State → Turn → Bool)
    (pseudoEvasions : State → List State)
    (s : State) : List State :=
  (pseudoEvasions s).filter fun s' => !isInCheckAfter s' Turn.def

def tier1Checks {State : Type}
    (isInCheckAfter : State → Turn → Bool)
    (pseudoChecks : State → List (Bool × State))
    (pseudoEvasions : State → List State)
    (forbidUchifuzume : Bool)
    (s : State) : List State :=
  ((pseudoChecks s).filter fun m =>
    isInCheckAfter m.2 Turn.def &&
    !(forbidUchifuzume && m.1 && (tier0Evasions isInCheckAfter pseudoEvasions m.2).isEmpty)
  ).map Prod.snd

theorem thm_63_tier0_evasions_iff {State : Type}
    (isInCheckAfter : State → Turn → Bool)
    (pseudoEvasions : State → List State)
    (s s' : State) :
    s' ∈ tier0Evasions isInCheckAfter pseudoEvasions s ↔
      s' ∈ pseudoEvasions s ∧ isInCheckAfter s' Turn.def = false := by
  simp [tier0Evasions, List.mem_filter]

theorem thm_63_uchifuzume_sound_complete {State : Type}
    (isInCheckAfter : State → Turn → Bool)
    (pseudoChecks : State → List (Bool × State))
    (pseudoEvasions : State → List State)
    (s s' : State) :
    s' ∈ tier1Checks isInCheckAfter pseudoChecks pseudoEvasions true s ↔
      ∃ isDropPawn : Bool,
        (isDropPawn, s') ∈ pseudoChecks s ∧
        isInCheckAfter s' Turn.def = true ∧
        ¬ (isDropPawn = true ∧ tier0Evasions isInCheckAfter pseudoEvasions s' = []) := by
  simp only [tier1Checks, List.mem_map, List.mem_filter, Bool.true_and, Bool.and_eq_true,
    Bool.not_eq_true', Bool.and_eq_false_iff, List.isEmpty_eq_false_iff]
  constructor
  · rintro ⟨⟨dp, st⟩, ⟨hmem, hchk, hnot⟩, rfl⟩
    refine ⟨dp, hmem, hchk, ?_⟩
    rintro ⟨rfl, hemp⟩
    simp [hemp] at hnot
  · rintro ⟨dp, hmem, hchk, hnot⟩
    refine ⟨(dp, s'), ⟨hmem, hchk, ?_⟩, rfl⟩
    cases dp
    · left; rfl
    · right
      cases hev : tier0Evasions isInCheckAfter pseudoEvasions s' with
      | nil => exact absurd ⟨rfl, hev⟩ hnot
      | cons _ _ => simp

theorem thm_63_uchifuzume_allow_all_checks {State : Type}
    (isInCheckAfter : State → Turn → Bool)
    (pseudoChecks : State → List (Bool × State))
    (pseudoEvasions : State → List State)
    (s s' : State) :
    s' ∈ tier1Checks isInCheckAfter pseudoChecks pseudoEvasions false s ↔
      ∃ isDropPawn : Bool,
        (isDropPawn, s') ∈ pseudoChecks s ∧
        isInCheckAfter s' Turn.def = true := by
  simp [tier1Checks, List.mem_map, List.mem_filter]

end Task63UchifuzumeCompleteness

#print axioms thm_63_tier0_evasions_iff
#print axioms thm_63_uchifuzume_sound_complete
#print axioms thm_63_uchifuzume_allow_all_checks

section Task64GhiRelaxationConditions

/- Exact ancestor dependency set `DepSet(t)` of an `LBTree`:
   positions referenced by `repetition` leaves that are not bound by an ancestor inside `t`. -/
mutual
  def depSet {Pos : Type} [DecidableEq Pos] : LBTree Pos → List Pos
    | .noChecks _ => []
    | .repetition p => [p]
    | .boundExhausted _ => []
    | .attackAll p cs => (depSetList cs).filter (· != p)
    | .defendChoice p c => (depSet c).filter (· != p)

  def depSetList {Pos : Type} [DecidableEq Pos] : List (LBTree Pos) → List Pos
    | [] => []
    | c :: cs => depSet c ++ depSetList cs
end

theorem mem_depSetList {Pos : Type} [DecidableEq Pos] {c : LBTree Pos}
    {cs : List (LBTree Pos)} {x : Pos} (hc : c ∈ cs) (hx : x ∈ depSet c) :
    x ∈ depSetList cs := by
  induction cs with
  | nil => cases hc
  | cons hd tl ih =>
      simp only [depSetList, List.mem_append]
      rcases List.mem_cons.mp hc with rfl | htl
      · exact Or.inl hx
      · exact Or.inr (ih htl)

/-- Sufficiency of `DepSet(t) ⊆ hist` for `ValidLBTree G true hist t` (TASK-64):
    If `t` is valid under some `h0`, then `t` is valid under ANY `hist` containing `depSet t`. -/
theorem thm_64_dep_subset_hist_sound {Pos : Type} [DecidableEq Pos] (G : Game Pos) :
    ∀ (t : LBTree Pos) (h0 hist : List Pos),
      ValidLBTree G true h0 t →
      (∀ x ∈ depSet t, x ∈ hist) →
      ValidLBTree G true hist t
  | .noChecks _, _, _, hv, _ => by simpa [ValidLBTree] using hv
  | .repetition p, _, _, _, hsub => by simpa [ValidLBTree] using hsub p (by simp [depSet])
  | .boundExhausted _, _, _, hv, _ => by simpa [ValidLBTree] using hv
  | .attackAll p cs, h0, hist, hv, hsub => by
      simp only [ValidLBTree] at hv ⊢
      rcases hv with ⟨hatk, hcov, hvalid_cs⟩
      refine ⟨hatk, hcov, fun c hc => ?_⟩
      apply thm_64_dep_subset_hist_sound G c (p :: h0) (p :: hist) (hvalid_cs c hc)
      intro x hx
      by_cases hxp : x = p
      · subst hxp; exact List.mem_cons_self
      · apply List.mem_cons_of_mem
        apply hsub
        simp only [depSet, List.mem_filter, bne_iff_ne, ne_eq]
        exact ⟨mem_depSetList hc hx, hxp⟩
  | .defendChoice p c, h0, hist, hv, hsub => by
      simp only [ValidLBTree] at hv ⊢
      rcases hv with ⟨hdef, hm, hmem, hvc⟩
      refine ⟨hdef, hm, hmem, ?_⟩
      apply thm_64_dep_subset_hist_sound G c (p :: h0) (p :: hist) hvc
      intro x hx
      by_cases hxp : x = p
      · subst hxp; exact List.mem_cons_self
      · apply List.mem_cons_of_mem
        apply hsub
        simp only [depSet, List.mem_filter, bne_iff_ne, ne_eq]
        exact ⟨hx, hxp⟩

/-- Empty dependency set (`depSet t = []`) guarantees soundness under ARBITRARY `hist`,
    justifying DAG/TT sharing even when `in_degree > 1` (TASK-64). -/
theorem thm_64_empty_dep_sound_any_hist {Pos : Type} [DecidableEq Pos] (G : Game Pos)
    (t : LBTree Pos) (h0 : List Pos)
    (hv : ValidLBTree G true h0 t) (hemp : depSet t = []) :
    ∀ hist, ValidLBTree G true hist t := by
  intro hist
  exact thm_64_dep_subset_hist_sound G t h0 hist hv (fun x hx => by simp [hemp] at hx)

theorem thm_64_empty_dep_lb_sound {Pos : Type} [DecidableEq Pos] (G : Game Pos)
    (t : LBTree Pos) (h0 : List Pos) (d : Nat)
    (hv : ValidLBTree G true h0 t) (hemp : depSet t = []) (hle : leOptNat d (lbVal t)) :
    ∀ hist, ¬ WHistB G d t.pos hist := by
  intro hist
  exact thm_17_guarded_lb_hist_soundness G d t hist
    (thm_64_empty_dep_sound_any_hist G t h0 hv hemp hist) hle

end Task64GhiRelaxationConditions

#print axioms thm_64_dep_subset_hist_sound
#print axioms thm_64_empty_dep_sound_any_hist
#print axioms thm_64_empty_dep_lb_sound

section Task65GlobalSoundness

/-- Unified proof-carrying solver bundle combining:
    - `DecomposedBridgeObligations` (`ASM-BRIDGE-01..03`)
    - Upper bound `U` (`WPos`)
    - `SatBound` Option 1 lower bound `L` (`ValidLBTree ... true`)
    - Sequential mudaai reduction chain (`ChainPreserves` + `ExactPrice`)
    - `Sakui` completeness certification (`ShortestPos` + `CookFreeAt`) -/
structure GlobalSolverBundle {S_spec M_spec S_impl M_impl : Type}
    (B_spec : ShogiRulesetBridge S_spec M_spec)
    (B_impl : ShogiRulesetBridge S_impl M_impl)
    (R : S_spec → S_impl → Prop)
    (s_spec : S_spec) (s_impl : S_impl)
    (U L : Nat) (p0 : S_spec → S_spec → Nat) (ps : List (S_spec → S_spec → Nat))
    (v_mudaai v_sakui : Nat) (m_sakui : S_spec) where
  bridge : DecomposedBridgeObligations B_spec B_impl R
  rel : R s_spec s_impl
  upper_mate : WPos B_impl.toGame U s_impl
  lb_tree : LBTree S_impl
  lb_pos : lb_tree.pos = s_impl
  lb_valid : ValidLBTree B_impl.toGame true [] lb_tree
  lb_bound : leOptNat L (lbVal lb_tree)
  mudaai_chain : ChainPreserves B_spec.toGame p0 ps
  mudaai_exact : ExactPrice B_spec.toGame (lastPrice p0 ps) s_spec v_mudaai
  sakui_short : ShortestPos B_spec.toGame s_spec (v_sakui + 1)
  sakui_cook : CookFreeAt B_spec.toGame s_spec v_sakui m_sakui

/-- Global Soundness Theorem (TASK-65) -/
theorem thm_65_global_solver_soundness {S_spec M_spec S_impl M_impl : Type}
    {B_spec : ShogiRulesetBridge S_spec M_spec}
    {B_impl : ShogiRulesetBridge S_impl M_impl}
    {R : S_spec → S_impl → Prop}
    {s_spec : S_spec} {s_impl : S_impl}
    {U L : Nat} {p0 : S_spec → S_spec → Nat} {ps : List (S_spec → S_spec → Nat)}
    {v_mudaai v_sakui : Nat} {m_sakui : S_spec}
    (hb : GlobalSolverBundle B_spec B_impl R s_spec s_impl U L p0 ps v_mudaai v_sakui m_sakui) :
    WPos B_spec.toGame U s_spec ∧
    ¬ WPos B_spec.toGame L s_spec ∧
    L < U ∧
    ExactPrice B_spec.toGame p0 s_spec v_mudaai ∧
    (∀ n, ShortestPos B_spec.toGame s_spec n → n = v_sakui + 1) ∧
    (∀ m' ∈ B_spec.toGame.succ s_spec, WPos B_spec.toGame v_sakui m' → m' = m_sakui) := by
  have hspec_u : WPos B_spec.toGame U s_spec :=
    (thm_58_decomposed_wpos_equiv B_spec B_impl R hb.bridge U s_spec s_impl hb.rel).mpr hb.upper_mate
  have himpl_not_l : ¬ WPos B_impl.toGame L s_impl := by
    have hlb := thm_40_bridge_satbound_sound B_impl hb.lb_tree L hb.lb_valid hb.lb_bound
    rw [hb.lb_pos] at hlb
    exact hlb
  have hspec_not_l : ¬ WPos B_spec.toGame L s_spec := by
    intro hw
    exact himpl_not_l
      ((thm_58_decomposed_wpos_equiv B_spec B_impl R hb.bridge L s_spec s_impl hb.rel).mp hw)
  have hlt : L < U := by
    apply Classical.byContradiction
    intro hle
    have hle' : U ≤ L := Nat.le_of_not_lt hle
    exact hspec_not_l (wpos_mono B_spec.toGame hle' hspec_u)
  have hmudaai : ExactPrice B_spec.toGame p0 s_spec v_mudaai :=
    (thm_33_seq_exact_preservation B_spec.toGame p0 ps hb.mudaai_chain s_spec v_mudaai).mp
      hb.mudaai_exact
  have hsakui := thm_48_sakui_bundle_soundness B_spec.toGame hb.sakui_short hb.sakui_cook
  exact ⟨hspec_u, hspec_not_l, hlt, hmudaai, hsakui.1, hsakui.2⟩

/-- Global NoMate Soundness Theorem (TASK-65) -/
theorem thm_65_global_nomate_soundness {S_spec M_spec S_impl M_impl : Type}
    (B_spec : ShogiRulesetBridge S_spec M_spec)
    (B_impl : ShogiRulesetBridge S_impl M_impl)
    (R : S_spec → S_impl → Prop)
    (hbridge : DecomposedBridgeObligations B_spec B_impl R)
    (S_nomate : S_impl → Prop)
    (hclosed : IsClosedDefenderSet B_impl.toGame S_nomate)
    (s_spec : S_spec) (s_impl : S_impl)
    (hrel : R s_spec s_impl) (hs : S_nomate s_impl) :
    (∀ d, ¬ WPos B_spec.toGame d s_spec) ∧
    (∀ d, ¬ WHistB B_spec.toGame d s_spec []) := by
  have hno_impl : ∀ d, ¬ WPos B_impl.toGame d s_impl :=
    fun d => thm_40_bridge_nomate_sound B_impl S_nomate hclosed d s_impl hs
  have hno_spec : ∀ d, ¬ WPos B_spec.toGame d s_spec := by
    intro d hw
    exact hno_impl d ((thm_58_decomposed_wpos_equiv B_spec B_impl R hbridge d s_spec s_impl hrel).mp hw)
  refine ⟨hno_spec, fun d hh => ?_⟩
  exact hno_spec d (histB_implies_pos B_spec.toGame d s_spec [] hh)

end Task65GlobalSoundness

#print axioms thm_65_global_solver_soundness
#print axioms thm_65_global_nomate_soundness

section Task69GhiAdversarial

/-- Minimal 3-node game showing LBTree sharing without `depSet t ⊆ hist` is UNSOUND:
    0(atk) -> [1, 2], 1(def) -> [0], 2(def, mated) -> [].
    At hist=[0], `t = defendChoice 1 (repetition 0)` is valid with `lbVal t = infinite` (≥ 2),
    yet at hist=[], `WHistB lbShareGame 2 1 []` holds (1 -> 0 -> 2). -/
def lbShareGame : Game Nat where
  turn n := if n = 0 then Turn.atk else Turn.def
  succ n := match n with
    | 0 => [1, 2]
    | 1 => [0]
    | _ => []
  isMated n := n == 2

theorem thm_69_unsound_lb_sharing_without_depset :
    let t : LBTree Nat := LBTree.defendChoice 1 (LBTree.repetition 0)
    depSet t = [0] ∧
    ValidLBTree lbShareGame true [0] t ∧
    leOptNat 2 (lbVal t) ∧
    WHistB lbShareGame 2 t.pos [] := by
  intro t
  refine ⟨by decide, ?_, trivial, ?_⟩
  · simp [t, ValidLBTree, lbShareGame, LBTree.pos]
  · dsimp only [t, LBTree.pos]
    refine Or.inr ⟨by decide, Or.inr ⟨rfl, fun q hq => ?_⟩⟩
    have hq0 : q = 0 := by simpa [lbShareGame] using hq
    subst hq0
    refine Or.inr ⟨by decide, Or.inl ⟨rfl, 2, by simp [lbShareGame], ?_⟩⟩
    exact ⟨by decide, rfl, rfl⟩

/-- Cross-history Upper-Bound / Mate sharing without `P_now ⊆ P_proof` is UNSOUND (TASK-69). -/
theorem thm_69_unsound_ub_sharing_cross_history :
    WHistB ceGame 3 4 [1, 0] ∧
    ¬ WHistB ceGame 3 4 [3, 2, 0] ∧
    ¬ (∀ x ∈ ([3, 2, 0] : List Nat), x ∈ ([1, 0] : List Nat)) := by
  refine ⟨thm_01_path1_wins, thm_01_path2_loses 3, ?_⟩
  intro h
  have : (3 : Nat) ∈ ([1, 0] : List Nat) := h 3 (by simp)
  simp at this

end Task69GhiAdversarial

#print axioms thm_69_unsound_lb_sharing_without_depset
#print axioms thm_69_unsound_ub_sharing_cross_history

-- Complete #print axioms audit for all 14 helper theorems (TASK-74)
#print axioms leOptNat_of_succ
#print axioms leOptNat_of_add1
#print axioms leOptNat_min_left
#print axioms leOptNat_min_right
#print axioms leOptNat_lbFold_mem
#print axioms whistB_not_mem_hist
#print axioms list_max_witness
#print axioms sim_unit_wins_2
#print axioms sim_exact_2_unit
#print axioms sim_exact_2_zero1
#print axioms sim_exact_2_zero2
#print axioms sim_safe_not_both_zero
#print axioms normalizeCell_idempotent
#print axioms mem_depSetList

section Task71To75Obligations

/-- TASK-71: Upper bound U + Lower bound (U - 1) certifies ShortestPos at U. -/
theorem thm_71_shortest_from_ub_lb {Pos : Type} (G : Game Pos) {root : Pos} {U : Nat}
    (_hU : 1 ≤ U) (hub : WPos G U root) (hlb : ¬ WPos G (U - 1) root) :
    ShortestPos G root U := by
  refine ⟨hub, fun n hn => ?_⟩
  have hle : n ≤ U - 1 := Nat.le_pred_of_lt hn
  intro hwn
  exact hlb (wpos_mono G hle hwn)

/-- TASK-71: Fail-Closed verification gate: UNKNOWN/INVALID never satisfy Soundness. -/
inductive CertStatus | valid | invalid | unknown
deriving DecidableEq, Repr

theorem thm_71_fail_closed_gate (st : CertStatus) (sound : Prop)
    (_hgate : st = .valid → sound) (hnot : st ≠ .valid) : ¬ (st = .valid ∧ sound) := by
  intro ⟨hv, _⟩
  exact hnot hv

/-- TASK-72: Dual-king defender uchifuzume model (`forbid` vs `allow`). -/
def dualKingEvasions {State : Type}
    (hasAtkKing : Bool)
    (isInCheckAfter : State → Turn → Bool)
    (pseudoEvasions : State → List (Bool × State))
    (tier0AtkChecks : State → List State)
    (forbidDefUchifuzume : Bool)
    (s : State) : List State :=
  ((pseudoEvasions s).filter fun m =>
    !isInCheckAfter m.2 Turn.def &&
    !(forbidDefUchifuzume && hasAtkKing && m.1 && isInCheckAfter m.2 Turn.atk &&
      (tier0AtkChecks m.2).isEmpty)
  ).map Prod.snd

/-- TASK-72: In SINGLE_KING (`hasAtkKing = false`), `forbid` and `allow` are observationally identical. -/
theorem thm_72_single_king_obs_equiv {State : Type}
    (isInCheckAfter : State → Turn → Bool)
    (pseudoEvasions : State → List (Bool × State))
    (tier0AtkChecks : State → List State)
    (s : State) :
    dualKingEvasions false isInCheckAfter pseudoEvasions tier0AtkChecks true s =
    dualKingEvasions false isInCheckAfter pseudoEvasions tier0AtkChecks false s := by
  simp [dualKingEvasions]

/-- TASK-72: In DUAL_KING (`hasAtkKing = true`), a defender pawn-drop counter-check
    with no attacker replies separates `forbid` (empty) from `allow` (non-empty). -/
theorem thm_72_dual_king_uchifuzume_separation :
    let chk := fun (_ : Nat) (t : Turn) => match t with | .atk => true | .def => false
    dualKingEvasions true chk (fun _ => [(true, 1)]) (fun _ => []) true 0 = [] ∧
    dualKingEvasions true chk (fun _ => [(true, 1)]) (fun _ => []) false 0 = [1] := by
  decide

/-- TASK-73: PRE-03a complement override collision witness:
    Two distinct explicit defender hand counts (0 vs 1) with identical board & attacker hand
    produce the exact same BoardKeySpec when defender hand is computed as complement. -/
def pre03aComplementKey (boardPawn atkPawn _defPawn : Nat) : BoardKeySpec where
  board _ := boardPawn
  blackHand i := if i.val = 1 then atkPawn else 0
  whiteHand i := if i.val = 1 then (18 - boardPawn - atkPawn) else 0
  turn := Turn.atk

theorem thm_73_pre03a_hand_collision_witness :
    pre03aComplementKey 0 1 0 = pre03aComplementKey 0 1 1 := rfl

/-- TASK-74: Concrete non-vacuity witness for `GlobalSolverBundle` using a 1-ply mate bridge. -/
def mate1Bridge : ShogiRulesetBridge Nat Nat where
  turn n := if n = 0 then Turn.atk else Turn.def
  isInCheck n t := decide (n = 1 ∧ t = Turn.def)
  legalChecks n := if n = 0 then [1] else []
  legalEvasions _ := []
  applyMove _ m := m

theorem thm_74_global_bundle_nonvacuous :
    Nonempty (GlobalSolverBundle mate1Bridge mate1Bridge (fun a b => a = b)
      0 0 1 0 (fun _ _ => 1) [] 1 0 1) := by
  refine ⟨{
    bridge := ?_
    rel := rfl
    upper_mate := ?_
    lb_tree := LBTree.boundExhausted 0
    lb_pos := rfl
    lb_valid := ?_
    lb_bound := by simp [lbVal, leOptNat]
    mudaai_chain := trivial
    mudaai_exact := ?_
    sakui_short := ?_
    sakui_cook := ?_
  }⟩
  · refine ⟨fun _ _ h => by subst h; rfl, fun _ _ h => by subst h; rfl, ?_, ?_, ?_, ?_⟩
    · intro s1 s2 h _ m1 hm1; subst h; exact ⟨m1, hm1, rfl⟩
    · intro s1 s2 h _ m2 hm2; subst h; exact ⟨m2, hm2, rfl⟩
    · intro s1 s2 h _ m1 hm1; subst h; exact ⟨m1, hm1, rfl⟩
    · intro s1 s2 h _ m2 hm2; subst h; exact ⟨m2, hm2, rfl⟩
  · refine Or.inr (Or.inl ⟨rfl, 1, by simp [mate1Bridge, ShogiRulesetBridge.toGame], ?_⟩)
    exact ⟨rfl, by simp [mate1Bridge, ShogiRulesetBridge.toGame]⟩
  · simp [ValidLBTree, mate1Bridge, ShogiRulesetBridge.toGame]
  · refine ⟨⟨1, PriceWins.atk (k := 0) (q := 1) rfl (by simp [mate1Bridge, ShogiRulesetBridge.toGame])
      (PriceWins.mated rfl (by simp [mate1Bridge, ShogiRulesetBridge.toGame])) (by decide)⟩,
      fun n hn h hw => ?_⟩
    have hn0 : n = 0 := by omega
    subst hn0
    cases hw with
    | mated ht _ => simp [mate1Bridge, ShogiRulesetBridge.toGame] at ht
    | atk _ _ _ hcost => simp [lastPrice] at hcost
    | defender hdef _ _ _ _ => simp [mate1Bridge, ShogiRulesetBridge.toGame] at hdef
  · refine ⟨?_, fun n hn => ?_⟩
    · refine Or.inr (Or.inl ⟨rfl, 1, by simp [mate1Bridge, ShogiRulesetBridge.toGame], ?_⟩)
      exact ⟨rfl, by simp [mate1Bridge, ShogiRulesetBridge.toGame]⟩
    · have hn0 : n = 0 := by omega
      subst hn0
      intro ⟨ht, _⟩
      simp [mate1Bridge, ShogiRulesetBridge.toGame] at ht
  · refine ⟨rfl, by simp [mate1Bridge, ShogiRulesetBridge.toGame], ?_, ?_⟩
    · exact ⟨rfl, by simp [mate1Bridge, ShogiRulesetBridge.toGame]⟩
    · intro m' hm' hne
      simp [mate1Bridge, ShogiRulesetBridge.toGame] at hm'
      exact absurd hm' hne

/-- TASK-75: UNKNOWN (e.g. budget exhaustion) does not imply absence of cooks (`CookFreeAt`). -/
theorem thm_75_unknown_not_defect_free :
    ∃ (G : Game Nat) (p m : Nat) (st : CertStatus),
      st = .unknown ∧ ¬ CookFreeAt G p 0 m := by
  refine ⟨varCookGame, 3, 4, .unknown, rfl, ?_⟩
  intro hc
  have h4 := hc.2.2.2 5 (by simp [varCookGame]) (by decide)
  exact h4 ⟨rfl, by simp [varCookGame]⟩

end Task71To75Obligations

#print axioms thm_71_shortest_from_ub_lb
#print axioms thm_71_fail_closed_gate
#print axioms thm_72_single_king_obs_equiv
#print axioms thm_72_dual_king_uchifuzume_separation
#print axioms thm_73_pre03a_hand_collision_witness
#print axioms thm_74_global_bundle_nonvacuous
#print axioms thm_75_unknown_not_defect_free

section Task76To80Formalization

/-- TASK-76: Parsed SFEN input domain separating board, attacker hand, explicit defender hand, and turn. -/
@[ext]
structure ParsedSfenInput where
  board : Fin 81 → Nat
  atkHand : Fin 8 → Nat
  defHand : Fin 8 → Nat
  turn : Turn

def pre03aMapKey (total : Fin 8 → Nat) (boardCount : (Fin 81 → Nat) → Fin 8 → Nat)
    (inp : ParsedSfenInput) : BoardKeySpec where
  board := inp.board
  blackHand := inp.atkHand
  whiteHand i := if i.val = 0 then 0 else total i - boardCount inp.board i - inp.atkHand i
  turn := inp.turn

def strictMapKey (inp : ParsedSfenInput) : BoardKeySpec where
  board := inp.board
  blackHand := inp.atkHand
  whiteHand := inp.defHand
  turn := inp.turn

def serializeStrictKey (k : BoardKeySpec) : ParsedSfenInput where
  board := k.board
  atkHand := k.blackHand
  defHand := k.whiteHand
  turn := k.turn

/-- TASK-76: Exact iff condition for two distinct inputs collapsing to the same ExactBoardKey under PRE-03a. -/
theorem thm_76_sfen_collision_iff (total : Fin 8 → Nat)
    (boardCount : (Fin 81 → Nat) → Fin 8 → Nat) (inp1 inp2 : ParsedSfenInput) :
    pre03aMapKey total boardCount inp1 = pre03aMapKey total boardCount inp2 ↔
      inp1.board = inp2.board ∧ inp1.atkHand = inp2.atkHand ∧ inp1.turn = inp2.turn := by
  constructor
  · intro h
    refine ⟨?_, ?_, ?_⟩
    · funext i; exact congrFun (congrArg BoardKeySpec.board h) i
    · funext i; exact congrFun (congrArg BoardKeySpec.blackHand h) i
    · exact congrArg BoardKeySpec.turn h
  · rintro ⟨hb, ha, ht⟩
    ext i
    · exact congrFun hb i
    · exact congrFun ha i
    · simp only [pre03aMapKey, hb, ha]
    · exact ht

/-- TASK-76: Strict SFEN round-trip and injectivity (root-position binding guarantee). -/
theorem thm_76_strict_roundtrip (k : BoardKeySpec) :
    strictMapKey (serializeStrictKey k) = k := by
  ext i <;> rfl

theorem thm_76_strict_injective (inp1 inp2 : ParsedSfenInput) :
    strictMapKey inp1 = strictMapKey inp2 ↔ inp1 = inp2 := by
  constructor
  · intro h
    ext i
    · exact congrFun (congrArg BoardKeySpec.board h) i
    · exact congrFun (congrArg BoardKeySpec.blackHand h) i
    · exact congrFun (congrArg BoardKeySpec.whiteHand h) i
    · exact congrArg BoardKeySpec.turn h
  · intro h; subst h; rfl

/-- TASK-78: Multi-ply (3-ply), defender-branching (`1 -> [2, 3]`), non-empty mudaai reduction chain
    witness for `GlobalSolverBundle`.
    - `0` (atk) -> `1` (def, in check)
    - `1` (def) -> `2` (atk, e.g. king move/capture), `3` (atk, e.g. interposition)
    - `2` (atk) -> `4` (mated), `3` (atk) -> `4` (mated)
    - `p0 = unitCost3`: all edges cost 1 (`ExactPrice = 3`).
    - `p1 = red13Cost`: reduces `(1, 3)` to 0 while `(1, 2)` remains 1 (`ExactPrice` preserved at every node). -/
def mate3BranchBridge : ShogiRulesetBridge Nat Nat where
  turn n := if n = 0 ∨ n = 2 ∨ n = 3 then Turn.atk else Turn.def
  isInCheck n t := decide ((n = 1 ∨ n = 4) ∧ t = Turn.def)
  legalChecks n := match n with
    | 0 => [1]
    | 2 => [4]
    | 3 => [4]
    | _ => []
  legalEvasions n := if n = 1 then [2, 3] else []
  applyMove _ m := m

def unitCost3 : Nat → Nat → Nat := fun _ _ => 1
def red13Cost : Nat → Nat → Nat := fun x y => if x = 1 ∧ y = 3 then 0 else 1

theorem mate3_p1_preserves :
    ∀ s b, (∃ h, PriceWins mate3BranchBridge.toGame red13Cost h b s) ↔
           (∃ h, PriceWins mate3BranchBridge.toGame unitCost3 h b s) := by
  apply thm_27_global_value_preservation mate3BranchBridge.toGame (u := 1)
  · intro x y; by_cases h : x = 1 ∧ y = 3 <;> simp [red13Cost, unitCost3, h]
  · intro x y hne
    have hnot : ¬(x = 1 ∧ y = 3) := fun hc => hne hc.1
    simp [red13Cost, unitCost3, hnot]
  · intro b ⟨h, hw⟩
    cases hw with
    | mated _ hm => simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hm
    | atk hatk _ _ _ => simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hatk
    | @defender h' _ _ _ _ _ hcap hall =>
        have h2_mem : (2 : Nat) ∈ mate3BranchBridge.toGame.succ 1 := by
          simp [mate3BranchBridge, ShogiRulesetBridge.toGame]
        have hc2 : red13Cost 1 2 ≤ b := hcap 2 h2_mem
        have hb1 : 1 ≤ b := by simpa [red13Cost] using hc2
        have hw2 : PriceWins mate3BranchBridge.toGame red13Cost h' (b - 1) 2 := by
          simpa [red13Cost] using hall 2 h2_mem
        cases hw2 with
        | mated ht _ => simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at ht
        | @atk _ _ k _ q _ hmem hq hcost =>
            have hq4 : q = 4 := by simpa [mate3BranchBridge, ShogiRulesetBridge.toGame] using hmem
            subst hq4
            have hcost1 : 1 + k ≤ b - 1 := by simpa [red13Cost] using hcost
            have hb2 : 2 ≤ b := by omega
            refine ⟨2, PriceWins.defender rfl (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame])
              ⟨2, h2_mem⟩ (fun q hq => by simp [unitCost3]; omega) (fun q hq => ?_)⟩
            have hq23 : q = 2 ∨ q = 3 := by
              simpa [mate3BranchBridge, ShogiRulesetBridge.toGame] using hq
            rcases hq23 with rfl | rfl
            · exact PriceWins.atk (k := 0) (q := 4)
                (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame])
                (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame])
                (PriceWins.mated rfl (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame]))
                (by simp [unitCost3]; omega)
            · exact PriceWins.atk (k := 0) (q := 4)
                (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame])
                (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame])
                (PriceWins.mated rfl (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame]))
                (by simp [unitCost3]; omega)
        | defender hdef _ _ _ _ => simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hdef

theorem thm_78_multipath_bundle_nonvacuous :
    Nonempty (GlobalSolverBundle mate3BranchBridge mate3BranchBridge (fun a b => a = b)
      0 0 3 2 unitCost3 [red13Cost] 3 2 1) := by
  have h1_wpos : WPos mate3BranchBridge.toGame 2 1 := by
    refine Or.inr (Or.inr ⟨rfl, fun q hq => ?_⟩)
    have hq23 : q = 2 ∨ q = 3 := by
      simpa [mate3BranchBridge, ShogiRulesetBridge.toGame] using hq
    rcases hq23 with rfl | rfl
    · exact Or.inr (Or.inl ⟨rfl, 4, by simp [mate3BranchBridge, ShogiRulesetBridge.toGame],
        ⟨rfl, by simp [mate3BranchBridge, ShogiRulesetBridge.toGame]⟩⟩)
    · exact Or.inr (Or.inl ⟨rfl, 4, by simp [mate3BranchBridge, ShogiRulesetBridge.toGame],
        ⟨rfl, by simp [mate3BranchBridge, ShogiRulesetBridge.toGame]⟩⟩)
  have h0_not2 : ¬ WPos mate3BranchBridge.toGame 2 0 := by
    intro hw
    rcases hw with hw1 | ⟨_, q, hq, hwq⟩ | ⟨hdef, _⟩
    · rcases hw1 with hw0 | ⟨_, q, hq, hwq⟩ | ⟨hdef, _⟩
      · rcases hw0 with ⟨ht, _⟩; simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at ht
      · have hq1 : q = 1 := by simpa [mate3BranchBridge, ShogiRulesetBridge.toGame] using hq
        subst hq1
        rcases hwq with ⟨_, hm⟩; simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hm
      · simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hdef
    · have hq1 : q = 1 := by simpa [mate3BranchBridge, ShogiRulesetBridge.toGame] using hq
      subst hq1
      rcases hwq with hw0 | ⟨hatk, _⟩ | ⟨_, hall⟩
      · rcases hw0 with ⟨_, hm⟩; simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hm
      · simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hatk
      · have h2 := hall 2 (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame])
        rcases h2 with ⟨ht, _⟩; simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at ht
    · simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hdef
  refine ⟨{
    bridge := ?_
    rel := rfl
    upper_mate := Or.inr (Or.inl ⟨rfl, 1, by simp [mate3BranchBridge, ShogiRulesetBridge.toGame], h1_wpos⟩)
    lb_tree := LBTree.attackAll 0 [LBTree.defendChoice 1 (LBTree.boundExhausted 2)]
    lb_pos := rfl
    lb_valid := ?_
    lb_bound := by simp [lbVal, lbFold, add1Bound, minBound, leOptNat]
    mudaai_chain := ⟨mate3_p1_preserves, trivial⟩
    mudaai_exact := ?_
    sakui_short := ?_
    sakui_cook := ?_
  }⟩
  · refine ⟨fun _ _ h => by subst h; rfl, fun _ _ h => by subst h; rfl, ?_, ?_, ?_, ?_⟩
    · intro s1 s2 h _ m1 hm1; subst h; exact ⟨m1, hm1, rfl⟩
    · intro s1 s2 h _ m2 hm2; subst h; exact ⟨m2, hm2, rfl⟩
    · intro s1 s2 h _ m1 hm1; subst h; exact ⟨m1, hm1, rfl⟩
    · intro s1 s2 h _ m2 hm2; subst h; exact ⟨m2, hm2, rfl⟩
  · simp only [ValidLBTree, mate3BranchBridge, ShogiRulesetBridge.toGame]
    refine ⟨rfl, ?_, ?_⟩
    · intro q hq; simp at hq; subst hq
      exact ⟨LBTree.defendChoice 1 (LBTree.boundExhausted 2), by simp, rfl⟩
    · intro c hc; simp at hc; subst hc
      simp only [ValidLBTree, LBTree.pos]
      exact ⟨rfl, rfl, by simp, Or.inl rfl⟩
  · refine ⟨⟨3, PriceWins.atk (k := 2) (q := 1) rfl (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame])
      (PriceWins.defender rfl (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame])
        ⟨2, by simp [mate3BranchBridge, ShogiRulesetBridge.toGame]⟩
        (fun q hq => by
          have hq23 : q = 2 ∨ q = 3 := by simpa [mate3BranchBridge, ShogiRulesetBridge.toGame] using hq
          rcases hq23 with rfl | rfl <;> simp [lastPrice, red13Cost])
        (fun q hq => by
          have hq23 : q = 2 ∨ q = 3 := by simpa [mate3BranchBridge, ShogiRulesetBridge.toGame] using hq
          rcases hq23 with rfl | rfl
          · exact PriceWins.atk (k := 0) (q := 4)
              (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame])
              (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame])
              (PriceWins.mated rfl (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame]))
              (by simp [lastPrice, red13Cost])
          · exact PriceWins.atk (k := 0) (q := 4)
              (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame])
              (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame])
              (PriceWins.mated rfl (by simp [mate3BranchBridge, ShogiRulesetBridge.toGame]))
              (by simp [lastPrice, red13Cost])))
      (by simp [lastPrice, red13Cost])⟩, fun n hn h hw => ?_⟩
    cases hw with
    | mated ht _ => simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at ht
    | @atk _ _ k _ q _ hmem hq hcost =>
        have hq1 : q = 1 := by simpa [mate3BranchBridge, ShogiRulesetBridge.toGame] using hmem
        subst hq1
        have hck : 1 + k ≤ n := by simpa [lastPrice, red13Cost] using hcost
        cases hq with
        | mated _ hm => simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hm
        | atk hatk _ _ _ => simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hatk
        | @defender _ _ _ _ _ _ hcap2 hall2 =>
            have h2m : (2 : Nat) ∈ mate3BranchBridge.toGame.succ 1 := by
              simp [mate3BranchBridge, ShogiRulesetBridge.toGame]
            have hc2 : 1 ≤ k := by simpa [lastPrice, red13Cost] using hcap2 2 h2m
            have hw2 := hall2 2 h2m
            simp only [lastPrice, red13Cost] at hw2
            cases hw2 with
            | mated ht _ => simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at ht
            | @atk _ _ k2 _ q2 _ hmem2 _ hcost2 =>
                have hq4 : q2 = 4 := by simpa [mate3BranchBridge, ShogiRulesetBridge.toGame] using hmem2
                subst hq4
                have hc4 : 1 + k2 ≤ k - 1 := by simpa [lastPrice, red13Cost] using hcost2
                omega
            | defender hdef _ _ _ _ => simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hdef
    | defender hdef _ _ _ _ => simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hdef
  · refine ⟨Or.inr (Or.inl ⟨rfl, 1, by simp [mate3BranchBridge, ShogiRulesetBridge.toGame], h1_wpos⟩),
      fun n hn => ?_⟩
    have hn2 : n ≤ 2 := by omega
    intro hwn
    exact h0_not2 (wpos_mono mate3BranchBridge.toGame hn2 hwn)
  · refine ⟨rfl, by simp [mate3BranchBridge, ShogiRulesetBridge.toGame], h1_wpos, fun m' hm' hne => ?_⟩
    simp [mate3BranchBridge, ShogiRulesetBridge.toGame] at hm'
    exact absurd hm' hne

/-- TASK-79: Stage 2F Mudaai reduction step certificate and sequential chain soundness. -/
structure MudaaiStepCert (Pos : Type) where
  p_prev : Pos → Pos → Nat
  p_next : Pos → Pos → Nat
  u : Pos
  w : Pos

def ValidMudaaiStep {Pos : Type} (G : Game Pos) (st : MudaaiStepCert Pos) : Prop :=
  (∀ x y, st.p_next x y ≤ st.p_prev x y) ∧
  (∀ x y, x ≠ st.u → st.p_next x y = st.p_prev x y) ∧
  (∀ b, (∃ h, PriceWins G st.p_next h b st.u) → (∃ h, PriceWins G st.p_prev h b st.u))

def ValidMudaaiCertChain {Pos : Type} [DecidableEq Pos] (G : Game Pos)
    (p0 : Pos → Pos → Nat) : List (MudaaiStepCert Pos) → Prop
  | [] => True
  | s :: ss =>
      s.p_prev = p0 ∧
      ValidMudaaiStep G s ∧
      ValidMudaaiCertChain G s.p_next ss

def mudaaiFinalPrice {Pos : Type} (p0 : Pos → Pos → Nat) :
    List (MudaaiStepCert Pos) → (Pos → Pos → Nat)
  | [] => p0
  | s :: ss => mudaaiFinalPrice s.p_next ss

theorem thm_79_mudaai_cert_soundness {Pos : Type} [DecidableEq Pos] (G : Game Pos)
    (p0 : Pos → Pos → Nat) (steps : List (MudaaiStepCert Pos))
    (hvalid : ValidMudaaiCertChain G p0 steps) :
    ∀ s v, ExactPrice G (mudaaiFinalPrice p0 steps) s v ↔ ExactPrice G p0 s v := by
  induction steps generalizing p0 with
  | nil =>
      intro s v; rfl
  | cons st ss ih =>
      rcases hvalid with ⟨hprev, hstep, htail⟩
      rcases hstep with ⟨hle, hother, hlocal⟩
      have hpres : ∀ s b, (∃ h, PriceWins G st.p_next h b s) ↔ (∃ h, PriceWins G p0 h b s) := by
        rw [← hprev]
        exact thm_27_global_value_preservation G hle hother hlocal
      intro s v
      have htail_iff := ih st.p_next htail s v
      refine htail_iff.trans ?_
      constructor
      · intro ⟨hw, hmin⟩
        refine ⟨(hpres s v).mp hw, fun n hn h hwn => ?_⟩
        rcases (hpres s n).mpr ⟨h, hwn⟩ with ⟨h', hwn'⟩
        exact hmin n hn h' hwn'
      · intro ⟨hw, hmin⟩
        refine ⟨(hpres s v).mpr hw, fun n hn h hwn => ?_⟩
        rcases (hpres s n).mp ⟨h, hwn⟩ with ⟨h', hwn'⟩
        exact hmin n hn h' hwn'

theorem thm_79_mudaai_fail_closed (st : CertStatus) (sound : Prop)
    (hnot : st ≠ .valid) : ¬ (st = .valid ∧ sound) :=
  fun ⟨hv, _⟩ => hnot hv

/-- TASK-80: Stage 2G Compositional Completeness Certificate & UNKNOWN Fail-Closed gate. -/
structure CompletenessCertWitness {Pos : Type} (G : Game Pos)
    (p0 p_mudaai : Pos → Pos → Nat) (root m_sakui m_rep : Pos)
    (v_short v_mudaai : Nat) : Prop where
  short_ok : ShortestPos G root (v_short + 1)
  mudaai_pres : ∀ s v, ExactPrice G p_mudaai s v ↔ ExactPrice G p0 s v
  mudaai_val : ExactPrice G p_mudaai root v_mudaai
  cook_free_root : CookFreeAt G root v_short m_sakui
  rep_in_sakui : m_rep = m_sakui

theorem thm_80_completeness_composition {Pos : Type} (G : Game Pos)
    {p0 p_mudaai : Pos → Pos → Nat} {root m_sakui m_rep : Pos}
    {v_short v_mudaai : Nat}
    (hw : CompletenessCertWitness G p0 p_mudaai root m_sakui m_rep v_short v_mudaai) :
    (∀ n, ShortestPos G root n → n = v_short + 1) ∧
    ExactPrice G p0 root v_mudaai ∧
    (∀ m' ∈ G.succ root, WPos G v_short m' → m' = m_rep) := by
  have hsakui := thm_48_sakui_bundle_soundness G hw.short_ok hw.cook_free_root
  refine ⟨hsakui.1, (hw.mudaai_pres root v_mudaai).mp hw.mudaai_val, fun m' hm' hwm' => ?_⟩
  rw [hw.rep_in_sakui]
  exact hsakui.2 m' hm' hwm'

theorem thm_80_unknown_layer_fail_closed (layers : List CertStatus)
    (hunk : CertStatus.unknown ∈ layers) :
    ¬ (∀ s ∈ layers, s = CertStatus.valid) := by
  intro hall
  have heq := hall CertStatus.unknown hunk
  cases heq

end Task76To80Formalization

#print axioms thm_76_sfen_collision_iff
#print axioms thm_76_strict_roundtrip
#print axioms thm_76_strict_injective
#print axioms mate3_p1_preserves
#print axioms thm_78_multipath_bundle_nonvacuous
#print axioms thm_79_mudaai_cert_soundness
#print axioms thm_79_mudaai_fail_closed
#print axioms thm_80_completeness_composition
#print axioms thm_80_unknown_layer_fail_closed

end KageroPhase2
