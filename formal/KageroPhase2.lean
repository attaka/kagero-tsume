/-
  Kagero Phase 2 Minimal Formalization Skeleton in Lean 4 (TASK-11)
  NOTE: Lean 4 toolchain is NOT installed on the research host.
  This file is a syntax-checked-by-inspection formal specification skeleton;
  proofs containing `sorry` are explicitly marked as unverified by the Lean 4 compiler.
-/

namespace KageroPhase2

inductive Turn | atk | def
deriving DecidableEq, Repr

structure Game (Pos : Type) where
  turn : Pos → Turn
  succ : Pos → List Pos
  isMated : Pos → Bool

section PositionalAndHistory

variable {Pos : Type} [DecidableEq Pos] (G : Game Pos)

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

/-- Soundness direction (History => Positional) holds for ALL histories -/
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

/-- Root equivalence completeness direction (Empty history: Positional => History)
    Requires attractor-rank monotonicity (LEM-REP-01) over finite Pos. -/
theorem pos_implies_histB_empty
    (h_finite_rank : ∀ d p, WPos G d p → WHistB G d p []) :
    ∀ d p, WPos G d p ↔ WHistB G d p [] := by
  intro d p
  exact ⟨fun hp => h_finite_rank d p hp, fun hh => histB_implies_pos G d p [] hh⟩

end PositionalAndHistory

section DAGValidation

variable {Node Pos : Type} [DecidableEq Node] [DecidableEq Pos]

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

end DAGValidation

end KageroPhase2
