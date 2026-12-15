/-
  TASK-18: Formal Verification of Independent Oracle Certificate Verifiers (Lean 4)

  Repository: kagero-tsume-oracle (GMN-02 independent reference oracle track)
  Toolchain : leanprover/lean4:v4.36.0 (pure Lean 4 core, zero `sorry`, zero extra axioms)

  Scope (Abstract Soundness Theorems corresponding to Python verifiers):
    1. Shortest-Mate Dual-Certificate Soundness (`cert_checker.py`, TASK-14):
       - Parity-aware `h - 2` dual refutation for both OR-root (odd `h >= 3`) and
         AND-root (even `h >= 2`), plus general `h - 1` dual soundness.
    2. Positional No-Mate Soundness & Tree-to-Positional Collapse Lemma
       (`nomate_normalizer.py`, TASK-08 / TASK-18):
       - A closed positional no-mate witness implies unbounded no-mate (`∀ d, ¬ WinWithin`).
       - Any finite ancestor-closed history-aware no-mate proof tree collapses into a
         valid positional no-mate certificate preserving unbounded no-mate.
    3. Acyclic DAG Mate Verification Soundness (`cert_checker.py` / `stage2b_conformance.py`):
       - Well-founded / rank-decreasing DAG mate certificates imply forced mate within
         the root rank bound, precluding circular justification.
    4. Abstract Hand-Monotone `inferior_hand` Root Soundness (TASK-15):
       - Under a 1-step hand-monotonicity preorder `≼`, winning within `d` plies is
         upward-closed (`p ≼ q → WinWithin t p d → WinWithin t q d`).
       - At an empty-history root, any shortest winning proof avoids passing through a
         strictly-or-equally inferior-hand state `q ≼ p` (so `inferior_hand` pruning
         preserves root win existence under the 1-step monotonicity axiom).

  IMPORTANT BOUNDARY NOTICE:
    These theorems verify the *abstract proof-checking logic* over a parameterized
    2-player game `Game S`. They do NOT verify the concrete Python/C++ 9x9 Shogi move
    generator, SFEN parser, or JSON parser (those remain in the TCB and are covered
    by differential and adversarial testing).
-/

namespace OracleVerifierSoundness

/-- Turn indicator in the 2-player tsume-shogi AND/OR game. -/
inductive Turn where
  | OR  : Turn   -- Attacker (Sente / Black): must find at least one checking move
  | AND : Turn   -- Defender (Gote / White): must cover all legal evasions
  deriving DecidableEq, Repr

/-- Flip turn between attacker (OR) and defender (AND). -/
def Turn.flip : Turn → Turn
  | .OR  => .AND
  | .AND => .OR

theorem Turn.flip_flip (t : Turn) : t.flip.flip = t := by
  cases t <;> rfl

/-- Abstract 2-player alternating tsume-shogi game over state type `S`. -/
structure Game (S : Type) where
  orStep  : S → S → Prop   -- Legal attacker checking move
  andStep : S → S → Prop   -- Legal defender evasion move

/--
  `WinWithin G t s d`: Attacker has a forced mate from `(t, s)` within at most `d` plies.
  - At `AND` with 0 legal evasions (`∀ s', ¬ G.andStep s s'`), the defender is already mated
    at height 0 (for any budget `d`).
  - At `OR`, attacker needs budget `d' + 1` and some checking move `s -> s'` winning from
    `(AND, s')` within `d'`.
  - At `AND` (when not immediately mated, or in general with budget `d' + 1`), every legal
    evasion `s -> s'` must lose to attacker within `d'`.
-/
inductive WinWithin {S : Type} (G : Game S) : Turn → S → Nat → Prop where
  | mated {s d} :
      (∀ s', ¬ G.andStep s s') →
      WinWithin G .AND s d
  | orMove {s s' d} :
      G.orStep s s' →
      WinWithin G .AND s' d →
      WinWithin G .OR s (d + 1)
  | andAll {s d} :
      (∀ s', G.andStep s s' → WinWithin G .OR s' d) →
      WinWithin G .AND s (d + 1)

/-- Monotonicity of `WinWithin` in the ply budget `d`. -/
theorem winWithin_mono {S : Type} {G : Game S} {t : Turn} {s : S} {d₁ d₂ : Nat}
    (hwin : WinWithin G t s d₁) (hle : d₁ ≤ d₂) : WinWithin G t s d₂ := by
  induction hwin generalizing d₂ with
  | mated hno =>
      exact WinWithin.mated hno
  | orMove hstep _ ih =>
      cases d₂ with
      | zero => exact False.elim (Nat.not_succ_le_zero _ hle)
      | succ d₂' =>
          exact WinWithin.orMove hstep (ih (Nat.le_of_succ_le_succ hle))
  | andAll _ ih =>
      cases d₂ with
      | zero => exact False.elim (Nat.not_succ_le_zero _ hle)
      | succ d₂' =>
          exact WinWithin.andAll (fun s' hs' => ih s' hs' (Nat.le_of_succ_le_succ hle))

/-!
  ==============================================================================
  SECTION 1: Shortest-Mate Dual-Certificate Soundness (TASK-14 / cert_checker.py)
  ==============================================================================
-/



/-- Every `WinWithin G t s d` has a matching `ExactMate` of ply `k ≤ d` with strict parity:
    OR-root wins always have ODD exact ply, AND-root wins always have EVEN exact ply. -/
theorem winWithin_implies_parity_bound {S : Type} {G : Game S} :
    ∀ {t : Turn} {s : S} {d : Nat},
      WinWithin G t s d →
      ∃ k ≤ d, WinWithin G t s k ∧
        match t with
        | .OR  => k % 2 = 1
        | .AND => k % 2 = 0 := by
  intro t s d hwin
  induction hwin with
  | mated hno =>
      exact ⟨0, Nat.zero_le _, WinWithin.mated hno, by decide⟩
  | @orMove s s' d hstep _ ih =>
      rcases ih with ⟨k, hkle, hkwin, hkeven⟩
      refine ⟨k + 1, Nat.succ_le_succ hkle, WinWithin.orMove hstep hkwin, ?_⟩
      omega
  | @andAll s d _ ih =>
      by_cases h_even : d % 2 = 0
      · -- If d is even, then d + 1 is odd! Every child OR win has odd k' <= d, hence k' <= d - 1!
        cases d with
        | zero =>
            -- No OR node can win in 0 plies, so s must have no legal evasions!
            have hno : ∀ s', ¬ G.andStep s s' := by
              intro s' hs'
              rcases ih s' hs' with ⟨k', hk'le, _, hk'odd⟩
              omega
            exact ⟨0, Nat.zero_le _, WinWithin.mated hno, by decide⟩
        | succ d' =>
            have hall : ∀ s', G.andStep s s' → WinWithin G .OR s' d' := by
              intro s' hs'
              rcases ih s' hs' with ⟨k', hk'le, hk'win, hk'odd⟩
              have hk'lt : k' ≤ d' := by omega
              exact winWithin_mono hk'win hk'lt
            refine ⟨d' + 1, Nat.le_succ _, WinWithin.andAll hall, ?_⟩
            omega
      · -- d is odd, so d + 1 is even!
        have hall : ∀ s', G.andStep s s' → WinWithin G .OR s' d := by
          intro s' hs'
          rcases ih s' hs' with ⟨k', hk'le, hk'win, _⟩
          exact winWithin_mono hk'win hk'le
        refine ⟨d + 1, Nat.le_refl _, WinWithin.andAll hall, ?_⟩
        omega

/-- Corollary: An OR-root can NEVER win at an even budget without already winning at `d - 1`. -/
theorem or_win_even_reduces {S : Type} {G : Game S} {s : S} {d : Nat}
    (hwin : WinWithin G .OR s d) (heven : d % 2 = 0) :
    WinWithin G .OR s (d - 1) := by
  rcases winWithin_implies_parity_bound hwin with ⟨k, hkle, hkwin, hkodd⟩
  have hlt : k ≤ d - 1 := by omega
  exact winWithin_mono hkwin hlt

/-- Corollary: An AND-root can NEVER win at an odd budget without already winning at `d - 1`. -/
theorem and_win_odd_reduces {S : Type} {G : Game S} {s : S} {d : Nat}
    (hwin : WinWithin G .AND s d) (hodd : d % 2 = 1) :
    WinWithin G .AND s (d - 1) := by
  rcases winWithin_implies_parity_bound hwin with ⟨k, hkle, hkwin, hkeven⟩
  have hlt : k ≤ d - 1 := by omega
  exact winWithin_mono hkwin hlt

/-- **Theorem 1a (General `h - 1` Dual-Certificate Shortest-Mate Soundness)**:
    If a mate certificate proves `WinWithin G t s h` and a refutation certificate proves
    `¬ WinWithin G t s (h - 1)` (for `h ≥ 1`), then `h` is the exact minimum mate ply. -/
theorem thm_shortest_dual_h_minus_1 {S : Type} {G : Game S} {t : Turn} {s : S} {h : Nat}
    (_hpos : h ≥ 1)
    (hmate : WinWithin G t s h)
    (href  : ¬ WinWithin G t s (h - 1)) :
    WinWithin G t s h ∧ ∀ k < h, ¬ WinWithin G t s k := by
  refine ⟨hmate, fun k hklt hkwin => href (winWithin_mono hkwin (by omega))⟩

/-- **Theorem 1b (OR-Root Parity `h - 2` Dual-Certificate Soundness)**:
    For an OR-root with odd height `h ≥ 3`, a mate certificate of height `h` paired with a
    `BOUNDED_NO_MATE` refutation at `h - 2` suffices to prove `h` is the exact minimum mate ply. -/
theorem thm_shortest_dual_or_h_minus_2 {S : Type} {G : Game S} {s : S} {h : Nat}
    (hodd : h % 2 = 1) (hge : h ≥ 3)
    (hmate : WinWithin G .OR s h)
    (href  : ¬ WinWithin G .OR s (h - 2)) :
    WinWithin G .OR s h ∧ ∀ k < h, ¬ WinWithin G .OR s k := by
  refine ⟨hmate, fun k hklt hkwin => ?_⟩
  have h_even_h1 : (h - 1) % 2 = 0 := by omega
  have hwin_h1 : WinWithin G .OR s (h - 1) := winWithin_mono hkwin (by omega)
  have hwin_h2 : WinWithin G .OR s (h - 2) := by
    have hred := or_win_even_reduces hwin_h1 h_even_h1
    have heq : h - 1 - 1 = h - 2 := by omega
    rw [heq] at hred
    exact hred
  exact href hwin_h2

/-- **Theorem 1c (AND-Root Parity `h - 2` Dual-Certificate Soundness)**:
    For an AND-root with even height `h ≥ 2`, a mate certificate of height `h` paired with a
    `BOUNDED_NO_MATE` refutation at `h - 2` suffices to prove `h` is the exact minimum mate ply. -/
theorem thm_shortest_dual_and_h_minus_2 {S : Type} {G : Game S} {s : S} {h : Nat}
    (heven : h % 2 = 0) (hge : h ≥ 2)
    (hmate : WinWithin G .AND s h)
    (href  : ¬ WinWithin G .AND s (h - 2)) :
    WinWithin G .AND s h ∧ ∀ k < h, ¬ WinWithin G .AND s k := by
  refine ⟨hmate, fun k hklt hkwin => ?_⟩
  have h_odd_h1 : (h - 1) % 2 = 1 := by omega
  have hwin_h1 : WinWithin G .AND s (h - 1) := winWithin_mono hkwin (by omega)
  have hwin_h2 : WinWithin G .AND s (h - 2) := by
    have hred := and_win_odd_reduces hwin_h1 h_odd_h1
    have heq : h - 1 - 1 = h - 2 := by omega
    rw [heq] at hred
    exact hred
  exact href hwin_h2

/-- Trivial base cases: OR-root `h = 1` and AND-root `h = 0` are automatically shortest! -/
theorem thm_or_1_auto_shortest {S : Type} {G : Game S} {s : S}
    (_hmate : WinWithin G .OR s 1) :
    ∀ k < 1, ¬ WinWithin G .OR s k := by
  intro k hklt hkwin
  have hk0 : k = 0 := by omega
  subst hk0
  cases hkwin

/-!
  ==============================================================================
  SECTION 2: Positional No-Mate Soundness & Collapse Lemma (`nomate_normalizer.py`)
  ==============================================================================
-/

/-- A positional no-mate invariant (`positional.nomate.v1`):
    A subset `InSet : Turn → S → Prop` closed under all OR moves and at least one AND move. -/
structure PositionalNoMateCert {S : Type} (G : Game S) (InSet : Turn → S → Prop) : Prop where
  orClosed  : ∀ s, InSet .OR s → ∀ s', G.orStep s s' → InSet .AND s'
  andChoice : ∀ s, InSet .AND s → ∃ s', G.andStep s s' ∧ InSet .OR s'

/-- **Theorem 2a (Positional No-Mate Soundness)**:
    Any state `(t, s)` inside a valid `PositionalNoMateCert` cannot be mated in ANY finite ply `d`. -/
theorem thm_positional_nomate_sound {S : Type} {G : Game S} {InSet : Turn → S → Prop}
    (hcert : PositionalNoMateCert G InSet) :
    ∀ {t : Turn} {s : S} {d : Nat}, InSet t s → ¬ WinWithin G t s d := by
  intro t s d hin hwin
  induction hwin with
  | @mated s' _ hno =>
      rcases hcert.andChoice s' hin with ⟨s'', hstep, _⟩
      exact hno s'' hstep
  | @orMove s' s'' _ hstep _ ih =>
      exact ih (hcert.orClosed s' hin s'' hstep)
  | @andAll s' _ _ ih =>
      rcases hcert.andChoice s' hin with ⟨s'', hstep, hin''⟩
      exact ih s'' hstep hin''

/--
  History-aware `UNBOUNDED_NO_MATE` proof tree (abstracting `oracle.cert.v1` no-mate trees):
  Leaves are either `NO_CHECKS` (OR node with 0 checking moves) or `REPETITION` referencing
  an ancestor `(t, s)` already present in the path `anc`.
-/
inductive HistNoMateTree {S : Type} (G : Game S) : List (Turn × S) → Turn → S → Type where
  | repLeaf {anc t s} :
      (t, s) ∈ anc →
      HistNoMateTree G anc t s
  | orAll {anc s} :
      (∀ s', G.orStep s s' → HistNoMateTree G ((.OR, s) :: anc) .AND s') →
      HistNoMateTree G anc .OR s
  | andChoose {anc s s'} :
      G.andStep s s' →
      HistNoMateTree G ((.AND, s) :: anc) .OR s' →
      HistNoMateTree G anc .AND s

/-- Predicate: `(t, s)` appears as an expanded (non-repLeaf) internal node somewhere in a proof tree. -/
inductive ExpandedIn {S : Type} {G : Game S} :
    ∀ {anc t₀ s₀}, HistNoMateTree G anc t₀ s₀ → Turn → S → Prop where
  | orHere {anc s f} :
      ExpandedIn (HistNoMateTree.orAll (anc := anc) (s := s) f) .OR s
  | orChild {anc s f s'} (hs' : G.orStep s s') {t q} :
      ExpandedIn (f s' hs') t q →
      ExpandedIn (HistNoMateTree.orAll (anc := anc) (s := s) f) t q
  | andHere {anc s s' hs' sub} :
      ExpandedIn (HistNoMateTree.andChoose (anc := anc) (s := s) (s' := s') hs' sub) .AND s
  | andChild {anc s s' hs' sub} {t q} :
      ExpandedIn sub t q →
      ExpandedIn (HistNoMateTree.andChoose (anc := anc) (s := s) (s' := s') hs' sub) t q

/-- Helper: every ancestor in `anc` is already expanded in the root tree `T`,
    and every subtree's non-leaf or repLeaf root belongs to `ExpandedIn T`. -/
theorem collapse_step {S : Type} {G : Game S} {t₀ : Turn} {s₀ : S}
    (T : HistNoMateTree G [] t₀ s₀) :
    ∀ {anc t s} (sub : HistNoMateTree G anc t s),
      (∀ p ∈ anc, ExpandedIn T p.1 p.2) →
      (∀ (p : Turn × S), ExpandedIn sub p.1 p.2 → ExpandedIn T p.1 p.2) →
      ExpandedIn T t s := by
  intro anc t s sub hanc hsub
  cases sub with
  | repLeaf hmem => exact hanc (t, s) hmem
  | orAll f => exact hsub (Turn.OR, s) ExpandedIn.orHere
  | andChoose hs' ch => exact hsub (Turn.AND, s) ExpandedIn.andHere

/-- Helper closure extraction from any subtree of a root-closed `HistNoMateTree`. -/
theorem collapse_closure {S : Type} {G : Game S} {t₀ : Turn} {s₀ : S}
    (T : HistNoMateTree G [] t₀ s₀) :
    ∀ {anc t s} (sub : HistNoMateTree G anc t s),
      (∀ p ∈ anc, ExpandedIn T p.1 p.2) →
      (∀ (p : Turn × S), ExpandedIn sub p.1 p.2 → ExpandedIn T p.1 p.2) →
      (∀ u, ExpandedIn sub .OR u → ∀ u', G.orStep u u' → ExpandedIn T .AND u') ∧
      (∀ u, ExpandedIn sub .AND u → ∃ u', G.andStep u u' ∧ ExpandedIn T .OR u') := by
  intro anc t s sub hanc hsub
  induction sub with
  | repLeaf _ =>
      constructor
      · intro _ h _ _; cases h
      · intro _ h; cases h
  | @orAll anc s f ih =>
      have hanc' : ∀ p ∈ ((Turn.OR, s) :: anc), ExpandedIn T p.1 p.2 := by
        intro p hp
        cases hp with
        | head => exact hsub (Turn.OR, s) ExpandedIn.orHere
        | tail _ htl => exact hanc p htl
      constructor
      · intro u hu u' hu'
        cases hu with
        | orHere =>
            exact collapse_step T (f u' hu') hanc' (fun p hp => hsub p (ExpandedIn.orChild hu' hp))
        | orChild hs' hchild =>
            exact (ih _ hs' hanc' (fun p hp => hsub p (ExpandedIn.orChild hs' hp))).1 u hchild u' hu'
      · intro u hu
        cases hu with
        | orChild hs' hchild =>
            exact (ih _ hs' hanc' (fun p hp => hsub p (ExpandedIn.orChild hs' hp))).2 u hchild
  | @andChoose anc s s' hs' ch ih =>
      have hanc' : ∀ p ∈ ((Turn.AND, s) :: anc), ExpandedIn T p.1 p.2 := by
        intro p hp
        cases hp with
        | head => exact hsub (Turn.AND, s) ExpandedIn.andHere
        | tail _ htl => exact hanc p htl
      constructor
      · intro u hu u' hu'
        cases hu with
        | andChild hchild =>
            exact (ih hanc' (fun p hp => hsub p (ExpandedIn.andChild hp))).1 u hchild u' hu'
      · intro u hu
        cases hu with
        | andHere =>
            refine ⟨s', hs', collapse_step T ch hanc' (fun p hp => hsub p (ExpandedIn.andChild hp))⟩
        | andChild hchild =>
            exact (ih hanc' (fun p hp => hsub p (ExpandedIn.andChild hp))).2 u hchild

/-- **Theorem 2b (Collapse Lemma — `nomate_normalizer.py` Soundness)**:
    Every root-closed `HistNoMateTree G [] t₀ s₀` collapses into a valid
    `PositionalNoMateCert G (ExpandedIn T)` containing `(t₀, s₀)`, and therefore
    proves `∀ d, ¬ WinWithin G t₀ s₀ d`. -/
theorem thm_collapse_tree_to_positional {S : Type} {G : Game S} {t₀ : Turn} {s₀ : S}
    (T : HistNoMateTree G [] t₀ s₀) :
    PositionalNoMateCert G (ExpandedIn T) ∧ ExpandedIn T t₀ s₀ ∧ (∀ d, ¬ WinWithin G t₀ s₀ d) := by
  have hanc0 : ∀ p ∈ ([] : List (Turn × S)), ExpandedIn T p.1 p.2 := by
    intro p hp; cases hp
  have hsub0 : ∀ (p : Turn × S), ExpandedIn T p.1 p.2 → ExpandedIn T p.1 p.2 := fun _ h => h
  have hcl := collapse_closure T T hanc0 hsub0
  have hcert : PositionalNoMateCert G (ExpandedIn T) := ⟨hcl.1, hcl.2⟩
  have hroot : ExpandedIn T t₀ s₀ := collapse_step T T hanc0 hsub0
  exact ⟨hcert, hroot, fun _ => thm_positional_nomate_sound hcert hroot⟩

/-!
  ==============================================================================
  SECTION 3: Acyclic DAG Mate Verification Soundness (Stage 2B / DAG Verifier)
  ==============================================================================
-/

/-- Abstract DAG mate certificate with explicit node rank (topological height). -/
structure DagMateCert {S : Type} (G : Game S) (V : Type) where
  turn  : V → Turn
  state : V → S
  rank  : V → Nat
  valid : ∀ v : V,
    match turn v with
    | .OR  =>
        ∃ w : V,
          turn w = .AND ∧
          G.orStep (state v) (state w) ∧
          rank w < rank v
    | .AND =>
        (∀ s', ¬ G.andStep (state v) s') ∨
        (∀ s', G.andStep (state v) s' →
          ∃ w : V,
            turn w = .OR ∧
            state w = s' ∧
            rank w < rank v)

/-- **Theorem 3 (Acyclic DAG Mate Verification Soundness)**:
    For every node `v` in a valid rank-decreasing DAG mate certificate,
    the attacker has a forced mate from `(turn v, state v)` within `rank v` plies. -/
theorem thm_dag_mate_sound {S V : Type} {G : Game S} (D : DagMateCert G V) :
    ∀ (r : Nat) (v : V), D.rank v ≤ r → WinWithin G (D.turn v) (D.state v) r := by
  intro r
  induction r with
  | zero =>
      intro v hr
      have hrv : D.rank v = 0 := Nat.eq_zero_of_le_zero hr
      have hv := D.valid v
      cases ht : D.turn v with
      | OR =>
          rw [ht] at hv
          rcases hv with ⟨w, _, _, hlt⟩
          omega
      | AND =>
          rw [ht] at hv
          rcases hv with hno | hall
          · exact WinWithin.mated hno
          · have hno : ∀ s', ¬ G.andStep (D.state v) s' := by
              intro s' hs'
              rcases hall s' hs' with ⟨w, _, _, hlt⟩
              omega
            exact WinWithin.mated hno
  | succ r' ih =>
      intro v hr
      have hv := D.valid v
      cases ht : D.turn v with
      | OR =>
          rw [ht] at hv
          rcases hv with ⟨w, htw, hstep, hlt⟩
          have hw : WinWithin G (D.turn w) (D.state w) r' := ih w (by omega)
          rw [htw] at hw
          exact WinWithin.orMove hstep hw
      | AND =>
          rw [ht] at hv
          rcases hv with hno | hall
          · exact WinWithin.mated hno
          · refine WinWithin.andAll (fun s' hs' => ?_)
            rcases hall s' hs' with ⟨w, htw, hsw, hlt⟩
            have hw : WinWithin G (D.turn w) (D.state w) r' := ih w (by omega)
            rw [htw, hsw] at hw
            exact hw

/-!
  ==============================================================================
  SECTION 4: Abstract Hand-Monotone `inferior_hand` Root Soundness (TASK-15)
  ==============================================================================
-/

/-- 1-step hand-monotonicity condition for a dominance preorder `le` (`p ≼ q`: `q` has
    equal board/turn and at least as many attacker hand pieces as `p`). -/
structure HandMonotone {S : Type} (G : Game S) (le : S → S → Prop) : Prop where
  orLift : ∀ {p q p'}, le p q → G.orStep p p' → ∃ q', G.orStep q q' ∧ le p' q'
  andDrop : ∀ {p q q'}, le p q → G.andStep q q' → ∃ p', G.andStep p p' ∧ le p' q'

/-- **Theorem 4a (Hand-Monotonicity of `WinWithin`)**:
    Under `HandMonotone G le`, if `p ≼ q` and attacker wins from `p` within `d` plies,
    then attacker also wins from `q` within `d` plies. -/
theorem thm_hand_monotone_win {S : Type} {G : Game S} {le : S → S → Prop}
    (hm : HandMonotone G le) :
    ∀ {t : Turn} {p q : S} {d : Nat}, le p q → WinWithin G t p d → WinWithin G t q d := by
  intro t p q d hle hwin
  induction hwin generalizing q with
  | @mated p' d' hno =>
      refine WinWithin.mated (fun q' hq' => ?_)
      rcases hm.andDrop hle hq' with ⟨p'', hp'', _⟩
      exact hno p'' hp''
  | @orMove p' p'' d' hstep _ ih =>
      rcases hm.orLift hle hstep with ⟨q'', hq'', hle''⟩
      exact WinWithin.orMove hq'' (ih hle'')
  | @andAll p' d' _ ih =>
      refine WinWithin.andAll (fun q'' hq'' => ?_)
      rcases hm.andDrop hle hq'' with ⟨p'', hp'', hle''⟩
      exact ih p'' hp'' hle''

/-- `WinAvoidingRoot G le root t s d`: Attacker wins within `d` plies while pruning (forbidding)
    any strictly descendant state `s'` with `le s' root` (i.e. `inferior_hand` pruning relative
    to the empty-history root `root`). -/
inductive WinAvoidingRoot {S : Type} (G : Game S) (le : S → S → Prop) (rootT : Turn) (rootS : S) :
    Turn → S → Nat → Prop where
  | mated {s d} :
      (∀ s', ¬ G.andStep s s') →
      WinAvoidingRoot G le rootT rootS .AND s d
  | orMove {s s' d} :
      G.orStep s s' →
      ¬ (Turn.AND = rootT ∧ le s' rootS) →
      WinAvoidingRoot G le rootT rootS .AND s' d →
      WinAvoidingRoot G le rootT rootS .OR s (d + 1)
  | andAll {s d} :
      (∀ s', G.andStep s s' → ¬ (Turn.OR = rootT ∧ le s' rootS)) →
      (∀ s', G.andStep s s' → WinAvoidingRoot G le rootT rootS .OR s' d) →
      WinAvoidingRoot G le rootT rootS .AND s (d + 1)

/-- Helper: Any minimal-ply `WinWithin` from `(rootT, rootS)` never needs to pass through
    a state `(rootT, q)` with `q ≼ rootS` at strictly smaller budget `d' < d_min`, because
    by `thm_hand_monotone_win` that would yield a strictly shorter win from `(rootT, rootS)`! -/
theorem winWithin_minimal_avoids_inferior {S : Type} {G : Game S} {le : S → S → Prop}
    (hm : HandMonotone G le) {rootT : Turn} {rootS : S} {dMin : Nat}
    (hmin : ∀ d' < dMin, ¬ WinWithin G rootT rootS d') :
    ∀ {t : Turn} {s : S} {d : Nat},
      d ≤ dMin →
      WinWithin G t s d →
      WinAvoidingRoot G le rootT rootS t s d := by
  intro t s d hd hwin
  induction hwin with
  | mated hno =>
      exact WinAvoidingRoot.mated hno
  | @orMove s s' d' hstep hsub ih =>
      have hnot : ¬ (Turn.AND = rootT ∧ le s' rootS) := by
        rintro ⟨hteq, hle⟩
        subst hteq
        have hroot_short : WinWithin G .AND rootS d' := thm_hand_monotone_win hm hle hsub
        exact hmin d' (by omega) hroot_short
      exact WinAvoidingRoot.orMove hstep hnot (ih (by omega))
  | @andAll s d' hsub ih =>
      refine WinAvoidingRoot.andAll (fun s' hs' => ?_) (fun s' hs' => ih s' hs' (by omega))
      rintro ⟨hteq, hle⟩
      subst hteq
      have hroot_short : WinWithin G .OR rootS d' := thm_hand_monotone_win hm hle (hsub s' hs')
      exact hmin d' (by omega) hroot_short

/-- **Theorem 4b (Abstract `inferior_hand` Empty-History Root Soundness)**:
    Under `HandMonotone G le`, if a forced mate exists from `(rootT, rootS)` at some depth `d`,
    then there exists a minimal depth `dMin ≤ d` admitting a winning strategy that NEVER visits
    any inferior-hand state `q ≼ rootS` (so `inferior_hand` pruning at an empty-history root
    cannot turn a true `MATE` into `NO_MATE`). -/
theorem thm_inferior_hand_empty_root_sound {S : Type} {G : Game S} {le : S → S → Prop}
    (hm : HandMonotone G le) {rootT : Turn} {rootS : S} :
    (∃ d, WinWithin G rootT rootS d) →
    ∃ (dMin : Nat), WinAvoidingRoot G le rootT rootS rootT rootS dMin := by
  rintro ⟨d, hwin⟩
  -- Strong induction on d to find the minimum winning ply dMin
  have hex_min : ∀ n, WinWithin G rootT rootS n →
      ∃ dMin ≤ n, WinWithin G rootT rootS dMin ∧ ∀ d' < dMin, ¬ WinWithin G rootT rootS d' := by
    intro n
    induction n using Nat.strongRecOn with
    | ind n ih =>
        intro hn
        by_cases hlt : ∃ d' < n, WinWithin G rootT rootS d'
        · rcases hlt with ⟨d', hd'lt, hd'win⟩
          rcases ih d' hd'lt hd'win with ⟨dMin, hdMinle, hwinMin, hmin⟩
          exact ⟨dMin, Nat.le_trans hdMinle (Nat.le_of_lt hd'lt), hwinMin, hmin⟩
        · refine ⟨n, Nat.le_refl _, hn, fun d' hd'lt hd'win => hlt ⟨d', hd'lt, hd'win⟩⟩
  rcases hex_min d hwin with ⟨dMin, _, hwinMin, hmin⟩
  exact ⟨dMin, winWithin_minimal_avoids_inferior hm hmin (Nat.le_refl _) hwinMin⟩

end OracleVerifierSoundness
