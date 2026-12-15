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

private theorem sim_safe_not_both_zero {p : Nat → Nat → Nat}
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

end KageroPhase2
