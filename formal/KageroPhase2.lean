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

end KageroPhase2
